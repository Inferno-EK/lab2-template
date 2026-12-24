module;

#include <charconv>
#include <cstdlib>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>

export module composition.application;

import app.gateway_service;
import adapters.http.drogon_server;
import adapters.http.service_clients;

namespace {

std::string getRequiredEnv(const char* name) {
    const char* value = std::getenv(name);

    if (!value || *value == '\0') {
        throw std::runtime_error(
            std::string("Environment variable ") + name + " is not set"
        );
    }

    return value;
}


std::uint16_t getHttpPort() {
    const char* value = std::getenv("HTTP_PORT");

    if (!value || *value == '\0') {
        return 8080;
    }

    unsigned int port = 0;
    const std::string portString(value);

    const auto [end, error] = std::from_chars(
        portString.data(),
        portString.data() + portString.size(),
        port
    );

    if (error != std::errc{} ||
        end != portString.data() + portString.size() ||
        port == 0 ||
        port > 65535) {
        throw std::runtime_error("Invalid HTTP_PORT");
    }

    return static_cast<std::uint16_t>(port);
}

}

export namespace composition {

void run() {
    const auto port = getHttpPort();

    adapters::http::FlightHttpClient flights(getRequiredEnv("FLIGHT_URL"));
    adapters::http::TicketHttpClient tickets(getRequiredEnv("TICKET_URL"));
    adapters::http::BonusHttpClient bonus(getRequiredEnv("BONUS_URL"));

    app::GatewayService service(flights, tickets, bonus, adapters::http::newTicketUid);

    adapters::http::run(service, port);
}

}
