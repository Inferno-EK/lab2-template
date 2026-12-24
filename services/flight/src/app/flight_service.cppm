module;

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

export module app.flight_service;

import domain.flight;
import app.flight_repository;

export namespace app {

    struct FlightPage {
        int page;
        std::int64_t totalElements;
        std::vector<domain::Flight> items;
    };

    class ValidationError : public std::invalid_argument {
    public:
        ValidationError(const std::string& field, const std::string& message)
            : std::invalid_argument(message), field(field) {}

        std::string field;
    };

    class FlightService {
    public:
        explicit FlightService(FlightRepository& repository)
            : repository_(repository) {}

        FlightPage listFlights(int page, int size) {
            if (page < 0) {
                throw ValidationError("page", "Must be non-negative");
            }

            if (size < 1 || size > 100) {
                throw ValidationError("size", "Must be between 1 and 100");
            }

            if (page == 0) page = 1;

            const auto offset = static_cast<std::int64_t>(page - 1) * size;
            const auto total = repository_.count();

            if (offset >= total) return {page, total, {}};

            return {page, total, repository_.findPage(offset, size)};
        }

        std::optional<domain::Flight> getFlight(const std::string& number) {
            validateNumber(number, "flightNumber");
            return repository_.findByNumber(number);
        }

        std::vector<domain::Flight> lookupFlights(
            const std::vector<std::string>& numbers
        ) {
            if (numbers.empty()) {
                throw ValidationError("flightNumbers", "Must not be empty");
            }

            std::unordered_set<std::string> uniqueNumbers;

            for (const auto& number : numbers) {
                validateNumber(number, "flightNumbers");

                if (!uniqueNumbers.insert(number).second) {
                    throw ValidationError("flightNumbers", "Numbers must be unique");
                }
            }

            return repository_.findByNumbers(numbers);
        }

        void checkHealth() {
            repository_.findPage(0, 1);
        }

    private:
        FlightRepository& repository_;

        static void validateNumber(
            const std::string& number,
            const std::string& field
        ) {
            // В VARCHAR(20) длина задана в символах UTF-8.
            int length = 0;
            for (unsigned char byte : number) {
                if ((byte & 0xC0) != 0x80) ++length;
            }

            if (length == 0 || length > 20 ||
                number.find('\0') != std::string::npos) {
                throw ValidationError(field, "Expected a flight number of 1 to 20 characters");
            }
        }
    };

}
