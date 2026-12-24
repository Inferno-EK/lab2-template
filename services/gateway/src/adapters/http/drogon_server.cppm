module;

#include <cstdint>
#include <drogon/drogon.h>
#include <trantor/utils/ConcurrentTaskQueue.h>

export module adapters.http.drogon_server;

import app.gateway_service;
import adapters.http.gateway_controller;

export namespace adapters::http {

void run(app::GatewayService& service, std::uint16_t port) {
    trantor::ConcurrentTaskQueue queue(4, "gateway-http");
    registerRoutes(service, queue);
    drogon::app().addListener("0.0.0.0", port);
    drogon::app().run();
}

}
