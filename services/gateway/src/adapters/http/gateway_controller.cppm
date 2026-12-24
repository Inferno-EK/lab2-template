module;

#include <drogon/drogon.h>
#include <trantor/utils/ConcurrentTaskQueue.h>

#include <charconv>
#include <exception>
#include <functional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

export module adapters.http.gateway_controller;

import app.gateway_service;
import app.errors;
import domain.gateway;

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
    trantor::ConcurrentTaskQueue& queue,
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
        } catch (const app::Unavailable& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k503ServiceUnavailable, "Service unavailable");
        } catch (const app::InvalidResponse& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k502BadGateway, "Invalid service response");
        } catch (const std::exception& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k500InternalServerError, "Internal server error");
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
    app::GatewayService& service,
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

Json::Value toJson(const domain::Privilege& privilege) {
    Json::Value json;
    json["balance"] = privilege.balance;
    json["status"] = privilege.status;
    return json;
}

Json::Value toJson(const domain::HistoryEntry& entry) {
    Json::Value json;
    json["date"] = entry.date;
    json["ticketUid"] = entry.ticketUid;
    json["balanceDiff"] = entry.balanceDiff;
    json["operationType"] = entry.operationType;
    return json;
}

Json::Value toJson(const domain::TicketDetails& details) {
    auto json = toJson(details.flight);
    json["ticketUid"] = details.ticket.ticketUid;
    json["price"] = details.ticket.price;
    json["status"] = details.ticket.status;
    return json;
}

Json::Value toJson(const std::vector<domain::TicketDetails>& tickets) {
    Json::Value items(Json::arrayValue);

    for (const auto& ticket : tickets) {
        items.append(toJson(ticket));
    }

    return items;
}

app::Purchase parsePurchase(const HttpRequestPtr& request) {
    const auto json = request->getJsonObject();
    if (!json || !json->isObject()) {
        throw app::ValidationError("body", "Expected a JSON object");
    }

    const auto& number = (*json)["flightNumber"];
    const auto& price = (*json)["price"];
    const auto& paidFromBalance = (*json)["paidFromBalance"];

    if (!number.isString()) {
        throw app::ValidationError("flightNumber", "Expected a string");
    }
    if (!price.isInt()) {
        throw app::ValidationError("price", "Expected a 32-bit integer");
    }
    if (!paidFromBalance.isBool()) {
        throw app::ValidationError("paidFromBalance", "Expected a boolean");
    }

    return {number.asString(), price.asInt(), paidFromBalance.asBool()};
}

HttpResponsePtr handleBuyTicket(
    app::GatewayService& service,
    const HttpRequestPtr& request
) {
    const auto result = service.buyTicket(
        request->getHeader("X-User-Name"),
        parsePurchase(request)
    );

    auto body = toJson(result.details);
    body["paidByMoney"] = result.paidByMoney;
    body["paidByBonuses"] = result.paidByBonuses;
    body["privilege"] = toJson(result.privilege);
    return jsonResponse(body);
}

HttpResponsePtr handleUserInfo(
    app::GatewayService& service,
    const std::string& username
) {
    const auto info = service.getUserInfo(username);
    Json::Value body;
    body["tickets"] = toJson(info.tickets);
    body["privilege"] = toJson(info.privilege);
    return jsonResponse(body);
}

HttpResponsePtr handleGetPrivilege(
    app::GatewayService& service,
    const std::string& username
) {
    const auto info = service.getPrivilege(username);

    auto body = toJson(info.privilege);
    body["history"] = Json::Value(Json::arrayValue);

    for (const auto& entry : info.history) {
        body["history"].append(toJson(entry));
    }

    return jsonResponse(body);
}

HttpResponsePtr handleGetTicket(
    app::GatewayService& service,
    const std::string& username,
    const std::string& ticketUid
) {
    const auto ticket = service.getTicket(username, ticketUid);

    if (!ticket) {
        return errorResponse(k404NotFound, "Ticket not found");
    }

    return jsonResponse(toJson(*ticket));
}

HttpResponsePtr handleCancelTicket(
    app::GatewayService& service,
    const std::string& username,
    const std::string& ticketUid
) {
    if (!service.cancelTicket(username, ticketUid)) {
        return errorResponse(k404NotFound, "Ticket not found");
    }

    auto response = HttpResponse::newHttpResponse();
    response->setStatusCode(k204NoContent);
    return response;
}

}

export namespace adapters::http {

void registerRoutes(
    app::GatewayService& service,
    trantor::ConcurrentTaskQueue& queue
) {
    drogon::app().registerHandler(
        "/manage/health",
        [](const HttpRequestPtr&, ResponseCallback&& callback) {
            callback(HttpResponse::newHttpResponse());
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/api/v1/flights",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleListFlights(service, request);
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/api/v1/me",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleUserInfo(service, request->getHeader("X-User-Name"));
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/api/v1/privilege",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleGetPrivilege(service, request->getHeader("X-User-Name"));
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/api/v1/tickets",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                if (request->method() == Post) {
                    return handleBuyTicket(service, request);
                }

                const auto& username = request->getHeader("X-User-Name");
                return jsonResponse(toJson(service.listTickets(username)));
            });
        },
        {Get, Post}
    );

    drogon::app().registerHandler(
        "/api/v1/tickets/{1}",
        [&service, &queue](
            const HttpRequestPtr& request,
            ResponseCallback&& callback,
            std::string ticketUid
        ) {
            dispatch(queue, std::move(callback), [
                &service, request, ticketUid = std::move(ticketUid)
            ] {
                const auto& username = request->getHeader("X-User-Name");
                if (request->method() == Delete) {
                    return handleCancelTicket(service, username, ticketUid);
                }

                return handleGetTicket(service, username, ticketUid);
            });
        },
        {Get, Delete}
    );
}

}
