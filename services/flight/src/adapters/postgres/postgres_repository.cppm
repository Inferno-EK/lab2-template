module;

#include <libpq-fe.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

export module adapters.postgres.postgres_repository;

import app.flight_repository;
import domain.flight;

export namespace adapters::postgres {

class PostgresRepository final : public app::FlightRepository {
public:
    explicit PostgresRepository(const std::string& connectionString);

    std::int64_t count() override;
    std::vector<domain::Flight> findPage(
        std::int64_t offset,
        int limit
    ) override;
    std::optional<domain::Flight> findByNumber(
        const std::string& number
    ) override;
    std::vector<domain::Flight> findByNumbers(
        const std::vector<std::string>& numbers
    ) override;

private:
    using Result = std::unique_ptr<PGresult, decltype(&PQclear)>;

    std::unique_ptr<PGconn, decltype(&PQfinish)> connection_;

    Result query(
        const std::string& sql,
        const std::vector<const char*>& params = {}
    );
};

}

namespace {

const std::string selectFlights = R"(
    SELECT f.flight_number,
           origin.city || ' ' || origin.name,
           destination.city || ' ' || destination.name,
           to_char(f.datetime AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS"Z"'),
           f.price
    FROM flight f
    JOIN airport origin ON origin.id = f.from_airport_id
    JOIN airport destination ON destination.id = f.to_airport_id
)";

domain::Flight mapFlight(PGresult* result, int row) {
    return {
        PQgetvalue(result, row, 0),
        PQgetvalue(result, row, 1),
        PQgetvalue(result, row, 2),
        PQgetvalue(result, row, 3),
        std::stoi(PQgetvalue(result, row, 4))
    };
}

std::vector<domain::Flight> mapFlights(PGresult* result) {
    const int rowCount = PQntuples(result);
    std::vector<domain::Flight> flights;
    flights.reserve(rowCount);

    for (int row = 0; row < rowCount; ++row) {
        flights.push_back(mapFlight(result, row));
    }

    return flights;
}

std::string toPostgresArray(const std::vector<std::string>& numbers) {
    std::string result = "{";

    for (const auto& number : numbers) {
        if (result.size() > 1) result += ',';
        result += '"';

        for (char character : number) {
            if (character == '"' || character == '\\') result += '\\';
            result += character;
        }

        result += '"';
    }

    return result + '}';
}

}

namespace adapters::postgres {

PostgresRepository::PostgresRepository(const std::string& connectionString)
    : connection_(PQconnectdb(connectionString.c_str()), PQfinish) {
    if (!connection_) {
        throw std::runtime_error("PostgreSQL connection allocation failed");
    }
}

PostgresRepository::Result PostgresRepository::query(
    const std::string& sql,
    const std::vector<const char*>& params
) {
    auto* connection = connection_.get();

    if (PQstatus(connection) != CONNECTION_OK) {
        PQreset(connection);

        if (PQstatus(connection) != CONNECTION_OK) {
            throw std::runtime_error(PQerrorMessage(connection));
        }
    }

    Result result(PQexecParams(
        connection,
        sql.c_str(),
        static_cast<int>(params.size()),
        nullptr,
        params.data(),
        nullptr,
        nullptr,
        0
    ), PQclear);

    if (!result || PQresultStatus(result.get()) != PGRES_TUPLES_OK) {
        throw std::runtime_error(PQerrorMessage(connection));
    }

    return result;
}

std::int64_t PostgresRepository::count() {
    const auto result = query("SELECT count(*) FROM flight");
    return std::stoll(PQgetvalue(result.get(), 0, 0));
}

std::vector<domain::Flight> PostgresRepository::findPage(
    std::int64_t offset,
    int limit
) {
    const auto limitValue = std::to_string(limit);
    const auto offsetValue = std::to_string(offset);

    const auto result = query(
        selectFlights + " ORDER BY f.id LIMIT $1 OFFSET $2",
        {limitValue.c_str(), offsetValue.c_str()}
    );

    return mapFlights(result.get());
}

std::optional<domain::Flight> PostgresRepository::findByNumber(
    const std::string& number
) {
    const auto result = query(
        selectFlights + " WHERE f.flight_number = $1",
        {number.c_str()}
    );

    if (PQntuples(result.get()) == 0) return std::nullopt;

    return mapFlight(result.get(), 0);
}

std::vector<domain::Flight> PostgresRepository::findByNumbers(
    const std::vector<std::string>& numbers
) {
    const auto array = toPostgresArray(numbers);
    const auto result = query(
        selectFlights + " WHERE f.flight_number = ANY($1::text[]) ORDER BY f.id",
        {array.c_str()}
    );

    return mapFlights(result.get());
}

}
