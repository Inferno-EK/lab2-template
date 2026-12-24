module;

#include <optional>
#include <string>
#include <vector>

export module app.flight_client;

import domain.gateway;

export namespace app {

    class FlightClient {
    public:
        virtual ~FlightClient() = default;

        virtual domain::FlightPage listFlights(int page, int size) = 0;
        virtual std::optional<domain::Flight> getFlight(
            const std::string& number
        ) = 0;
        virtual std::vector<domain::Flight> lookupFlights(
            const std::vector<std::string>& numbers
        ) = 0;
    };

}
