module;

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

export module app.flight_repository;

import domain.flight;

export namespace app {

    class FlightRepository {
    public:
        virtual ~FlightRepository() = default;

        virtual std::int64_t count() = 0;
        virtual std::vector<domain::Flight> findPage(
            std::int64_t offset,
            int limit
        ) = 0;
        virtual std::optional<domain::Flight> findByNumber(
            const std::string& number
        ) = 0;
        virtual std::vector<domain::Flight> findByNumbers(
            const std::vector<std::string>& numbers
        ) = 0;
    };

}
