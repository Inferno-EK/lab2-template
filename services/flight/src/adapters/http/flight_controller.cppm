module;

#include <drogon/drogon.h>
#include <trantor/utils/SerialTaskQueue.h>

#include <charconv>
#include <exception>
#include <functional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

export module adapters.http.flight_controller;

import app.flight_service;
import domain.flight;

namespace {

using namespace drogon;

using ResponseCallback =
    std::function<void(const HttpResponsePtr&)>;

HttpResponsePtr jsonResponse(
    const Json::Value& body,
    HttpStatusCode status = k200OK
) {
    auto response = HttpResponse::newHttpJsonResponse(body);
    response->setStatusCode(status);
    return response;
}

HttpResponsePtr errorResponse(
    HttpStatusCode status,
    const std::string& message
) {
    Json::Value body;
    body["message"] = message;
    return jsonResponse(body, status);
}

HttpResponsePtr validationError(const app::ValidationError& error) {
    Json::Value description;
    description["field"] = error.field;
    description["error"] = error.what();

    Json::Value body;
    body["message"] = "Validation failed";
    body["errors"].append(description);
    return jsonResponse(body, k400BadRequest);
}

void dispatch(
    trantor::SerialTaskQueue& queue,
    ResponseCallback callback,
    std::function<HttpResponsePtr()> handler
) {
    queue.runTaskInQueue([
        callback = std::move(callback),
        handler = std::move(handler)
    ] {
        HttpResponsePtr response;

        try {
            response = handler();
        } catch (const app::ValidationError& error) {
            response = validationError(error);
        } catch (const std::exception& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k503ServiceUnavailable, "Flight service unavailable");
        }

        callback(response);
    });
}

Json::Value toJson(const domain::Flight& flight) {
    Json::Value json;
    json["flightNumber"] = flight.flightNumber;
    json["fromAirport"] = flight.fromAirport;
    json["toAirport"] = flight.toAirport;
    json["date"] = flight.date;
    json["price"] = flight.price;
    return json;
}

Json::Value toJson(const std::vector<domain::Flight>& flights) {
    Json::Value items(Json::arrayValue);

    for (const auto& flight : flights) {
        items.append(toJson(flight));
    }

    return items;
}

int parseParameter(
    const HttpRequestPtr& request,
    const std::string& name,
    int defaultValue
) {
    const auto& params = request->getParameters();
    const auto it = params.find(name);
    if (it == params.end()) return defaultValue;

    const auto& value = it->second;
    int result = 0;
    const auto [end, error] = std::from_chars(
        value.data(),
        value.data() + value.size(),
        result
    );

    if (error != std::errc{} || end != value.data() + value.size()) {
        throw app::ValidationError(name, "Expected an integer");
    }

    return result;
}

HttpResponsePtr handleListFlights(
    app::FlightService& service,
    const HttpRequestPtr& request
) {
    const int page = parseParameter(request, "page", 1);
    const int size = parseParameter(request, "size", 10);
    const auto result = service.listFlights(page, size);

    Json::Value body;
    body["page"] = result.page;
    body["pageSize"] = static_cast<Json::UInt>(result.items.size());
    body["totalElements"] = static_cast<Json::Int64>(result.totalElements);
    body["items"] = toJson(result.items);
    return jsonResponse(body);
}

HttpResponsePtr handleGetFlight(
    app::FlightService& service,
    const std::string& number
) {
    const auto flight = service.getFlight(number);

    if (!flight) {
        return errorResponse(k404NotFound, "Flight not found");
    }

    return jsonResponse(toJson(*flight));
}

HttpResponsePtr handleLookupFlights(
    app::FlightService& service,
    const HttpRequestPtr& request
) {
    const auto json = request->getJsonObject();

    if (!json || !json->isObject() || !(*json)["flightNumbers"].isArray()) {
        throw app::ValidationError("flightNumbers", "Expected an array of strings");
    }

    std::vector<std::string> numbers;

    for (const auto& value : (*json)["flightNumbers"]) {
        if (!value.isString()) {
            throw app::ValidationError("flightNumbers", "Expected an array of strings");
        }

        numbers.push_back(value.asString());
    }

    return jsonResponse(toJson(service.lookupFlights(numbers)));
}

}

export namespace adapters::http {

void registerRoutes(
    app::FlightService& service,
    trantor::SerialTaskQueue& queue
) {
    drogon::app().registerHandler(
        "/manage/health",
        [&service, &queue](const HttpRequestPtr&, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service] {
                service.checkHealth();
                return HttpResponse::newHttpResponse();
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/internal/v1/flights",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleListFlights(service, request);
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/internal/v1/flights/{1}",
        [&service, &queue](
            const HttpRequestPtr&,
            ResponseCallback&& callback,
            std::string number
        ) {
            dispatch(queue, std::move(callback), [&service, number = std::move(number)] {
                return handleGetFlight(service, number);
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/internal/v1/flights/lookup",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleLookupFlights(service, request);
            });
        },
        {Post}
    );
}

}
