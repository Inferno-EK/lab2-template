module;

#include <drogon/drogon.h>
#include <trantor/utils/SerialTaskQueue.h>

#include <exception>
#include <functional>
#include <string>
#include <utility>
#include <vector>

export module adapters.http.ticket_controller;

import app.ticket_service;
import domain.ticket;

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
        } catch (const app::TicketConflict& error) {
            response = errorResponse(k409Conflict, error.what());
        } catch (const std::exception& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k503ServiceUnavailable, "Ticket service unavailable");
        }

        callback(response);
    });
}

Json::Value toJson(const domain::Ticket& ticket) {
    Json::Value json;
    json["ticketUid"] = ticket.ticketUid;
    json["flightNumber"] = ticket.flightNumber;
    json["price"] = ticket.price;
    json["status"] = ticket.status == domain::TicketStatus::Paid ? "PAID" : "CANCELED";
    return json;
}

app::TicketCreate parseCreate(const HttpRequestPtr& request) {
    const auto json = request->getJsonObject();

    if (!json || !json->isObject()) {
        throw app::ValidationError("body", "Expected a JSON object");
    }

    const auto& number = (*json)["flightNumber"];
    const auto& price = (*json)["price"];

    if (!number.isString()) {
        throw app::ValidationError("flightNumber", "Expected a string");
    }

    if (!price.isInt()) {
        throw app::ValidationError("price", "Expected a 32-bit integer");
    }

    return {number.asString(), price.asInt()};
}

HttpResponsePtr handleListTickets(
    app::TicketService& service,
    const std::string& username
) {
    Json::Value items(Json::arrayValue);

    for (const auto& ticket : service.listTickets(username)) {
        items.append(toJson(ticket));
    }

    return jsonResponse(items);
}

HttpResponsePtr handleGetTicket(
    app::TicketService& service,
    const std::string& username,
    const std::string& ticketUid
) {
    const auto ticket = service.getTicket(username, ticketUid);

    if (!ticket) {
        return errorResponse(k404NotFound, "Ticket not found");
    }

    return jsonResponse(toJson(*ticket));
}

HttpResponsePtr handlePutTicket(
    app::TicketService& service,
    const HttpRequestPtr& request,
    const std::string& ticketUid
) {
    const auto result = service.putTicket(
        request->getHeader("X-User-Name"),
        ticketUid,
        parseCreate(request)
    );

    return jsonResponse(toJson(result.ticket), result.created ? k201Created : k200OK);
}

HttpResponsePtr handleCancelTicket(
    app::TicketService& service,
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
    app::TicketService& service,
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
        "/internal/v1/tickets",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleListTickets(service, request->getHeader("X-User-Name"));
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/internal/v1/tickets/{1}",
        [&service, &queue](
            const HttpRequestPtr& request,
            ResponseCallback&& callback,
            std::string ticketUid
        ) {
            dispatch(queue, std::move(callback), [
                &service, request, ticketUid = std::move(ticketUid)
            ] {
                const auto& username = request->getHeader("X-User-Name");

                switch (request->method()) {
                case Get:
                    return handleGetTicket(service, username, ticketUid);
                case Put:
                    return handlePutTicket(service, request, ticketUid);
                case Delete:
                    return handleCancelTicket(service, username, ticketUid);
                default:
                    return errorResponse(k405MethodNotAllowed, "Method not allowed");
                }
            });
        },
        {Get, Put, Delete}
    );
}

}
