module;

#include <drogon/HttpClient.h>
#include <drogon/utils/Utilities.h>

#include <uuid/uuid.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

export module adapters.http.service_clients;

import app.flight_client;
import app.ticket_client;
import app.bonus_client;
import app.errors;
import domain.gateway;

namespace {

using namespace drogon;

HttpRequestPtr makeRequest(
    HttpMethod method,
    const std::string& path,
    const std::string& username = "",
    const Json::Value& body = {}
) {
    auto request = body.isNull()
        ? HttpRequest::newHttpRequest()
        : HttpRequest::newHttpJsonRequest(body);

    request->setMethod(method);
    request->setPathEncode(false);
    request->setPath("/internal/v1" + path);

    if (!username.empty()) {
        request->addHeader("X-User-Name", username);
    }

    return request;
}

HttpResponsePtr send(const HttpClientPtr& client, const HttpRequestPtr& request) {
    const auto [result, response] = client->sendRequest(request, 5.0);

    if (result != ReqResult::Ok || !response || response->statusCode() >= 500) {
        throw app::Unavailable("Unavailable service at " + request->path());
    }

    return response;
}

Json::Value readJson(const HttpResponsePtr& response, bool allowCreated = false) {
    const auto status = response->statusCode();
    if (status != k200OK && !(allowCreated && status == k201Created)) {
        throw app::InvalidResponse("Unexpected upstream status " + std::to_string(status));
    }

    const auto& json = response->getJsonObject();
    if (!json) throw app::InvalidResponse("Expected JSON response");
    return *json;
}

bool readCancellation(const HttpResponsePtr& response) {
    if (response->statusCode() == k404NotFound) return false;
    if (response->statusCode() == k204NoContent) return true;
    throw app::InvalidResponse("Unexpected cancellation response");
}

const Json::Value& field(const Json::Value& object, const char* name) {
    if (!object.isObject() || !object.isMember(name)) {
        throw app::InvalidResponse(std::string("Missing field: ") + name);
    }

    return object[name];
}

std::string text(const Json::Value& object, const char* name) {
    const auto& value = field(object, name);
    if (!value.isString() || value.asString().empty()) {
        throw app::InvalidResponse(std::string("Invalid string: ") + name);
    }

    return value.asString();
}

int integer(const Json::Value& object, const char* name, bool allowNegative = false) {
    const auto& value = field(object, name);

    if (!value.isInt() || (!allowNegative && value.asInt() < 0)) {
        throw app::InvalidResponse(std::string("Invalid number: ") + name);
    }

    return value.asInt();
}

domain::Flight parseFlight(const Json::Value& json) {
    return {
        text(json, "flightNumber"),
        text(json, "fromAirport"),
        text(json, "toAirport"),
        text(json, "date"),
        integer(json, "price")
    };
}

domain::Ticket parseTicket(const Json::Value& json) {
    const auto status = text(json, "status");
    if (status != "PAID" && status != "CANCELED") {
        throw app::InvalidResponse("Unknown ticket status");
    }

    return {
        text(json, "ticketUid"),
        text(json, "flightNumber"),
        integer(json, "price"),
        status
    };
}

domain::Privilege parsePrivilege(const Json::Value& json) {
    const auto status = text(json, "status");
    if (status != "BRONZE" && status != "SILVER" && status != "GOLD") {
        throw app::InvalidResponse("Unknown privilege status");
    }

    return {integer(json, "balance"), status};
}

domain::HistoryEntry parseEntry(const Json::Value& json) {
    const auto type = text(json, "operationType");
    if (type != "FILL_IN_BALANCE" && type != "DEBIT_THE_ACCOUNT") {
        throw app::InvalidResponse("Unknown operation type");
    }

    return {
        text(json, "date"),
        text(json, "ticketUid"),
        integer(json, "balanceDiff", true),
        type
    };
}

template <typename Item>
std::vector<Item> parseArray(const Json::Value& json, Item (*parse)(const Json::Value&)) {
    if (!json.isArray()) throw app::InvalidResponse("Expected an array");

    std::vector<Item> items;
    items.reserve(json.size());
    for (const auto& value : json) {
        items.push_back(parse(value));
    }

    return items;
}

}

export namespace adapters::http {

std::string newTicketUid() {
    uuid_t uid;
    uuid_generate_random(uid);

    char value[37];
    uuid_unparse_lower(uid, value);
    return value;
}

class FlightHttpClient final : public app::FlightClient {
public:
    explicit FlightHttpClient(const std::string& url)
        : client_(HttpClient::newHttpClient(url)) {}

    domain::FlightPage listFlights(int page, int size) override {
        auto request = makeRequest(Get, "/flights");
        request->setParameter("page", std::to_string(page));
        request->setParameter("size", std::to_string(size));

        const auto json = readJson(send(client_, request));
        const auto& total = field(json, "totalElements");
        auto items = parseArray(field(json, "items"), parseFlight);

        if (!total.isInt64() || total.asInt64() < 0 || integer(json, "page") != page ||
            items.size() > static_cast<std::size_t>(size)) {
            throw app::InvalidResponse("Invalid flight page");
        }

        return {page, total.asInt64(), std::move(items)};
    }

    std::optional<domain::Flight> getFlight(const std::string& number) override {
        const auto request = makeRequest(Get, "/flights/" + utils::urlEncodeComponent(number));
        const auto response = send(client_, request);
        if (response->statusCode() == k404NotFound) return std::nullopt;

        auto flight = parseFlight(readJson(response));
        if (flight.flightNumber != number) throw app::InvalidResponse("Flight number mismatch");
        return flight;
    }

    std::vector<domain::Flight> lookupFlights(
        const std::vector<std::string>& numbers
    ) override {
        Json::Value body;
        body["flightNumbers"] = Json::Value(Json::arrayValue);
        for (const auto& number : numbers) {
            body["flightNumbers"].append(number);
        }

        const auto request = makeRequest(Post, "/flights/lookup", "", body);
        return parseArray(readJson(send(client_, request)), parseFlight);
    }

private:
    HttpClientPtr client_;
};

class TicketHttpClient final : public app::TicketClient {
public:
    explicit TicketHttpClient(const std::string& url)
        : client_(HttpClient::newHttpClient(url)) {}

    std::vector<domain::Ticket> listTickets(const std::string& username) override {
        const auto request = makeRequest(Get, "/tickets", username);
        return parseArray(readJson(send(client_, request)), parseTicket);
    }

    std::optional<domain::Ticket> getTicket(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        const auto request = makeRequest(Get, "/tickets/" + ticketUid, username);
        const auto response = send(client_, request);
        if (response->statusCode() == k404NotFound) return std::nullopt;

        auto ticket = parseTicket(readJson(response));
        if (ticket.ticketUid != ticketUid) throw app::InvalidResponse("Ticket UID mismatch");
        return ticket;
    }

    domain::Ticket putTicket(
        const std::string& username,
        const std::string& ticketUid,
        const std::string& flightNumber,
        int price
    ) override {
        Json::Value body;
        body["flightNumber"] = flightNumber;
        body["price"] = price;

        const auto request = makeRequest(Put, "/tickets/" + ticketUid, username, body);
        const auto response = send(client_, request);
        if (response->statusCode() == k400BadRequest || response->statusCode() == k409Conflict) {
            throw app::TicketRejected("Ticket rejected: " + ticketUid);
        }

        return parseTicket(readJson(response, true));
    }

    bool cancelTicket(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        const auto request = makeRequest(Delete, "/tickets/" + ticketUid, username);
        return readCancellation(send(client_, request));
    }

private:
    HttpClientPtr client_;
};

class BonusHttpClient final : public app::BonusClient {
public:
    explicit BonusHttpClient(const std::string& url)
        : client_(HttpClient::newHttpClient(url)) {}

    domain::PrivilegeInfo getPrivilege(const std::string& username) override {
        const auto request = makeRequest(Get, "/privilege", username);
        const auto json = readJson(send(client_, request));
        return {parsePrivilege(json), parseArray(field(json, "history"), parseEntry)};
    }

    domain::Settlement applyBonus(
        const std::string& username,
        const std::string& ticketUid,
        int price,
        bool paidFromBalance
    ) override {
        Json::Value body;
        body["price"] = price;
        body["paidFromBalance"] = paidFromBalance;

        const auto request = makeRequest(
            Put, "/privilege/operations/" + ticketUid, username, body
        );
        const auto json = readJson(send(client_, request), true);
        return {integer(json, "paidByBonuses"), parsePrivilege(field(json, "privilege"))};
    }

    bool reverseBonus(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        const auto request = makeRequest(
            Delete, "/privilege/operations/" + ticketUid, username
        );
        return readCancellation(send(client_, request));
    }

private:
    HttpClientPtr client_;
};

}
