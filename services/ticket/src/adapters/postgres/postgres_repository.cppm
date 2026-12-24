module;

#include <libpq-fe.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

export module adapters.postgres.postgres_repository;

import app.ticket_repository;
import domain.ticket;

export namespace adapters::postgres {

class PostgresRepository final : public app::TicketRepository {
public:
    explicit PostgresRepository(const std::string& connectionString);

    std::vector<domain::Ticket> findByUser(
        const std::string& username
    ) override;
    std::optional<domain::Ticket> findByUid(
        const std::string& username,
        const std::string& ticketUid
    ) override;
    bool tryCreate(const domain::Ticket& ticket) override;
    bool cancel(
        const std::string& username,
        const std::string& ticketUid
    ) override;
    void checkHealth() override;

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

const std::string selectTickets =
    "SELECT ticket_uid, username, flight_number, price, status FROM ticket ";

domain::Ticket mapTicket(PGresult* result, int row) {
    const std::string status = PQgetvalue(result, row, 4);

    return {
        PQgetvalue(result, row, 0),
        PQgetvalue(result, row, 1),
        PQgetvalue(result, row, 2),
        std::stoi(PQgetvalue(result, row, 3)),
        status == "PAID" ? domain::TicketStatus::Paid : domain::TicketStatus::Canceled
    };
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

std::vector<domain::Ticket> PostgresRepository::findByUser(
    const std::string& username
) {
    const auto result = query(
        selectTickets + "WHERE username = $1 ORDER BY id",
        {username.c_str()}
    );

    const int rowCount = PQntuples(result.get());
    std::vector<domain::Ticket> tickets;
    tickets.reserve(rowCount);

    for (int row = 0; row < rowCount; ++row) {
        tickets.push_back(mapTicket(result.get(), row));
    }

    return tickets;
}

std::optional<domain::Ticket> PostgresRepository::findByUid(
    const std::string& username,
    const std::string& ticketUid
) {
    const auto result = query(
        selectTickets + "WHERE username = $1 AND ticket_uid = $2",
        {username.c_str(), ticketUid.c_str()}
    );

    if (PQntuples(result.get()) == 0) return std::nullopt;

    return mapTicket(result.get(), 0);
}

bool PostgresRepository::tryCreate(const domain::Ticket& ticket) {
    const auto price = std::to_string(ticket.price);
    const auto result = query(
        "INSERT INTO ticket (ticket_uid, username, flight_number, price, status) "
        "VALUES ($1, $2, $3, $4, 'PAID') "
        "ON CONFLICT (ticket_uid) DO NOTHING RETURNING id",
        {
            ticket.ticketUid.c_str(),
            ticket.username.c_str(),
            ticket.flightNumber.c_str(),
            price.c_str()
        }
    );

    return PQntuples(result.get()) == 1;
}

bool PostgresRepository::cancel(
    const std::string& username,
    const std::string& ticketUid
) {
    const auto result = query(
        "UPDATE ticket SET status = 'CANCELED' "
        "WHERE username = $1 AND ticket_uid = $2 AND status = 'PAID' "
        "RETURNING id",
        {username.c_str(), ticketUid.c_str()}
    );

    if (PQntuples(result.get()) == 1) return true;

    const auto ticket = findByUid(username, ticketUid);
    return ticket && ticket->status == domain::TicketStatus::Canceled;
}

void PostgresRepository::checkHealth() {
    query(selectTickets + "LIMIT 0");
}

}
