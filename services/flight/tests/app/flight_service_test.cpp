#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

import domain.flight;
import app.flight_repository;
import app.flight_service;

namespace {

class FakeFlightRepository final : public app::FlightRepository {
public:
    std::vector<domain::Flight> flights{
        {"AFL031", "Санкт-Петербург Пулково", "Москва Шереметьево", "2021-10-08T17:00:00Z", 1500},
        {"AFL032", "Москва Шереметьево", "Санкт-Петербург Пулково", "2021-10-09T17:00:00Z", 1800},
        {"AFL033", "Москва Шереметьево", "Санкт-Петербург Пулково", "2021-10-10T17:00:00Z", 1900}
    };

    int singleQueries = 0;
    int batchQueries = 0;
    bool available = true;

    std::int64_t count() override {
        return flights.size();
    }

    std::vector<domain::Flight> findPage(
        std::int64_t offset,
        int limit
    ) override {
        if (!available) throw std::runtime_error("Database unavailable");
        if (offset >= count()) return {};

        return {
            flights.begin() + offset,
            flights.begin() + std::min(count(), offset + limit)
        };
    }

    std::optional<domain::Flight> findByNumber(
        const std::string& number
    ) override {
        ++singleQueries;

        for (const auto& flight : flights) {
            if (flight.flightNumber == number) return flight;
        }

        return std::nullopt;
    }

    std::vector<domain::Flight> findByNumbers(
        const std::vector<std::string>& numbers
    ) override {
        ++batchQueries;
        std::vector<domain::Flight> result;

        for (const auto& flight : flights) {
            if (std::find(numbers.begin(), numbers.end(), flight.flightNumber) != numbers.end()) {
                result.push_back(flight);
            }
        }

        return result;
    }
};

class FlightServiceTest : public testing::Test {
protected:
    FakeFlightRepository repository;
    app::FlightService service{repository};
};

TEST_F(FlightServiceTest, ListsLastPartialPageWithTotalCount) {
    const auto page = service.listFlights(2, 2);

    EXPECT_EQ(page.page, 2);
    EXPECT_EQ(page.totalElements, 3);
    ASSERT_EQ(page.items.size(), 1);
    EXPECT_EQ(page.items.front().flightNumber, "AFL033");
}

TEST_F(FlightServiceTest, AcceptsZeroAsFirstPage) {
    const auto page = service.listFlights(0, 1);

    EXPECT_EQ(page.page, 1);
    ASSERT_EQ(page.items.size(), 1);
    EXPECT_EQ(page.items.front().flightNumber, "AFL031");
}

TEST_F(FlightServiceTest, ReturnsEmptyPageBeyondLastFlight) {
    const auto page = service.listFlights(std::numeric_limits<int>::max(), 100);
    EXPECT_EQ(page.totalElements, 3);
    EXPECT_TRUE(page.items.empty());
}

TEST_F(FlightServiceTest, RejectsInvalidPagination) {
    EXPECT_THROW(service.listFlights(-1, 10), app::ValidationError);
    EXPECT_THROW(service.listFlights(1, 0), app::ValidationError);
    EXPECT_THROW(service.listFlights(1, 101), app::ValidationError);
}

TEST_F(FlightServiceTest, FindsFlightByNumber) {
    const auto flight = service.getFlight("AFL031");

    ASSERT_TRUE(flight);
    EXPECT_EQ(flight->price, 1500);
    EXPECT_EQ(flight->fromAirport, "Санкт-Петербург Пулково");
    EXPECT_EQ(flight->toAirport, "Москва Шереметьево");
}

TEST_F(FlightServiceTest, ReturnsNoFlightForMissingNumber) {
    EXPECT_FALSE(service.getFlight("UNKNOWN"));
}

TEST_F(FlightServiceTest, RejectsInvalidNumbersBeforeQuery) {
    EXPECT_THROW(service.getFlight(""), app::ValidationError);
    EXPECT_THROW(service.getFlight(std::string(21, 'A')), app::ValidationError);
    EXPECT_THROW(service.getFlight(std::string("A\0B", 3)), app::ValidationError);
    EXPECT_EQ(repository.singleQueries, 0);
}

TEST_F(FlightServiceTest, LooksUpOnlyExistingFlightsInOneQuery) {
    const auto flights = service.lookupFlights({"AFL031", "UNKNOWN", "AFL033"});

    ASSERT_EQ(flights.size(), 2);
    EXPECT_EQ(flights[0].flightNumber, "AFL031");
    EXPECT_EQ(flights[1].flightNumber, "AFL033");
    EXPECT_EQ(repository.singleQueries, 0);
    EXPECT_EQ(repository.batchQueries, 1);
}

TEST_F(FlightServiceTest, RejectsInvalidBatchBeforeQuery) {
    EXPECT_THROW(service.lookupFlights({}), app::ValidationError);
    EXPECT_THROW(service.lookupFlights({"A", ""}), app::ValidationError);
    EXPECT_THROW(service.lookupFlights({"A", "A"}), app::ValidationError);
    EXPECT_EQ(repository.batchQueries, 0);
}

TEST_F(FlightServiceTest, ChecksReadinessEvenWhenTableIsEmpty) {
    repository.flights.clear();
    EXPECT_NO_THROW(service.checkHealth());

    repository.available = false;
    EXPECT_THROW(service.checkHealth(), std::runtime_error);
}

}
