module;

#include <cstdint>
#include <drogon/drogon.h>
#include <trantor/utils/SerialTaskQueue.h>

export module adapters.http.drogon_server;

import app.flight_service;
import adapters.http.flight_controller;

export namespace adapters::http {

void run(app::FlightService& service, std::uint16_t port) {
    // Один рабочий поток на соединение libpq.
    trantor::SerialTaskQueue queue("flight-postgres");
    registerRoutes(service, queue);
    drogon::app().addListener("0.0.0.0", port);
    drogon::app().run();
    queue.waitAllTasksFinished();
}

}
