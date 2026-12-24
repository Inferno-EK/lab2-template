module;

#include <drogon/drogon.h>
#include <trantor/utils/SerialTaskQueue.h>

#include <exception>
#include <functional>
#include <string>
#include <utility>

export module adapters.http.bonus_controller;

import app.bonus_service;
import domain.bonus;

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
        } catch (const app::BonusConflict& error) {
            response = errorResponse(k409Conflict, error.what());
        } catch (const std::exception& error) {
            LOG_ERROR << error.what();
            response = errorResponse(k503ServiceUnavailable, "Bonus service unavailable");
        }

        callback(response);
    });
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
    json["operationType"] = entry.type == domain::OperationType::FillInBalance
        ? "FILL_IN_BALANCE" : "DEBIT_THE_ACCOUNT";
    return json;
}

app::Purchase parsePurchase(const HttpRequestPtr& request) {
    const auto json = request->getJsonObject();

    if (!json || !json->isObject()) {
        throw app::ValidationError("body", "Expected a JSON object");
    }

    const auto& price = (*json)["price"];
    const auto& paidFromBalance = (*json)["paidFromBalance"];

    if (!price.isInt()) {
        throw app::ValidationError("price", "Expected a 32-bit integer");
    }

    if (!paidFromBalance.isBool()) {
        throw app::ValidationError("paidFromBalance", "Expected a boolean");
    }

    return {price.asInt(), paidFromBalance.asBool()};
}

HttpResponsePtr handleGetPrivilege(
    app::BonusService& service,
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

HttpResponsePtr handleApplyBonus(
    app::BonusService& service,
    const HttpRequestPtr& request,
    const std::string& ticketUid
) {
    const auto result = service.applyBonus(
        request->getHeader("X-User-Name"),
        ticketUid,
        parsePurchase(request)
    );

    Json::Value body;
    body["paidByBonuses"] = result.paidByBonuses;
    body["privilege"] = toJson(result.privilege);
    return jsonResponse(body, result.created ? k201Created : k200OK);
}

HttpResponsePtr handleReverseBonus(
    app::BonusService& service,
    const std::string& username,
    const std::string& ticketUid
) {
    if (!service.reverseBonus(username, ticketUid)) {
        return errorResponse(k404NotFound, "Bonus operation not found");
    }

    auto response = HttpResponse::newHttpResponse();
    response->setStatusCode(k204NoContent);
    return response;
}

}

export namespace adapters::http {

void registerRoutes(
    app::BonusService& service,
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
        "/internal/v1/privilege",
        [&service, &queue](const HttpRequestPtr& request, ResponseCallback&& callback) {
            dispatch(queue, std::move(callback), [&service, request] {
                return handleGetPrivilege(service, request->getHeader("X-User-Name"));
            });
        },
        {Get}
    );

    drogon::app().registerHandler(
        "/internal/v1/privilege/operations/{1}",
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
                case Put:
                    return handleApplyBonus(service, request, ticketUid);
                case Delete:
                    return handleReverseBonus(service, username, ticketUid);
                default:
                    return errorResponse(k405MethodNotAllowed, "Method not allowed");
                }
            });
        },
        {Put, Delete}
    );
}

}
