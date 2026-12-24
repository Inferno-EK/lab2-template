module;

#include <libpq-fe.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

export module adapters.postgres.postgres_repository;

import app.bonus_repository;
import domain.bonus;

export namespace adapters::postgres {

class PostgresRepository final : public app::BonusRepository {
public:
    explicit PostgresRepository(const std::string& connectionString);

    domain::PrivilegeInfo findByUser(const std::string& username) override;
    void update(
        const std::string& username,
        const std::string& ticketUid,
        bool createAccount,
        const Change& change
    ) override;
    void checkHealth() override;

private:
    using Result = std::unique_ptr<PGresult, decltype(&PQclear)>;

    std::unique_ptr<PGconn, decltype(&PQfinish)> connection_;

    void checkConnection();
    Result query(
        const char* sql,
        const std::vector<const char*>& params = {}
    );

    std::vector<domain::Operation> findOperations(
        const std::string& accountId,
        const std::string& ticketUid
    );
    void saveOperation(
        const std::string& accountId,
        const std::string& ticketUid,
        const domain::Operation& operation
    );
};

}

namespace {

domain::OperationType parseType(const std::string& value) {
    if (value == "FILL_IN_BALANCE") return domain::OperationType::FillInBalance;
    if (value == "DEBIT_THE_ACCOUNT") return domain::OperationType::DebitTheAccount;
    throw std::runtime_error("Unknown bonus operation");
}

}

namespace adapters::postgres {

PostgresRepository::PostgresRepository(const std::string& connectionString)
    : connection_(PQconnectdb(connectionString.c_str()), PQfinish) {
    if (!connection_) {
        throw std::runtime_error("PostgreSQL connection allocation failed");
    }
}

void PostgresRepository::checkConnection() {
    auto* connection = connection_.get();

    if (PQstatus(connection) != CONNECTION_OK) {
        PQreset(connection);

        if (PQstatus(connection) != CONNECTION_OK) {
            throw std::runtime_error(PQerrorMessage(connection));
        }
    }
}

PostgresRepository::Result PostgresRepository::query(
    const char* sql,
    const std::vector<const char*>& params
) {
    auto* connection = connection_.get();
    Result result(PQexecParams(
        connection,
        sql,
        static_cast<int>(params.size()),
        nullptr,
        params.data(),
        nullptr,
        nullptr,
        0
    ), PQclear);

    if (!result || (PQresultStatus(result.get()) != PGRES_TUPLES_OK &&
                    PQresultStatus(result.get()) != PGRES_COMMAND_OK)) {
        throw std::runtime_error(PQerrorMessage(connection));
    }

    return result;
}

domain::PrivilegeInfo PostgresRepository::findByUser(const std::string& username) {
    checkConnection();
    const auto result = query(R"(
        SELECT p.balance, p.status,
               to_char(h.datetime AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS"Z"'),
               h.ticket_uid, h.balance_diff, h.operation_type
        FROM privilege p
        LEFT JOIN privilege_history h ON h.privilege_id = p.id
        WHERE p.username = $1
        ORDER BY h.id
    )", {username.c_str()});

    domain::PrivilegeInfo info;
    const int rowCount = PQntuples(result.get());
    if (rowCount == 0) return info;

    info.privilege.balance = std::stoi(PQgetvalue(result.get(), 0, 0));
    info.privilege.status = PQgetvalue(result.get(), 0, 1);
    info.history.reserve(rowCount);

    for (int row = 0; row < rowCount; ++row) {
        if (PQgetisnull(result.get(), row, 3)) continue;

        info.history.push_back({
            PQgetvalue(result.get(), row, 2),
            PQgetvalue(result.get(), row, 3),
            std::stoi(PQgetvalue(result.get(), row, 4)),
            parseType(PQgetvalue(result.get(), row, 5))
        });
    }

    return info;
}

std::vector<domain::Operation> PostgresRepository::findOperations(
    const std::string& accountId,
    const std::string& ticketUid
) {
    const auto result = query(
        "SELECT purchase_price, balance_diff, operation_type "
        "FROM privilege_history WHERE privilege_id = $1 AND ticket_uid = $2 ORDER BY id",
        {accountId.c_str(), ticketUid.c_str()}
    );

    std::vector<domain::Operation> operations;
    for (int row = 0; row < PQntuples(result.get()); ++row) {
        operations.push_back({
            std::stoi(PQgetvalue(result.get(), row, 0)),
            std::stoi(PQgetvalue(result.get(), row, 1)),
            parseType(PQgetvalue(result.get(), row, 2))
        });
    }

    return operations;
}

void PostgresRepository::saveOperation(
    const std::string& accountId,
    const std::string& ticketUid,
    const domain::Operation& operation
) {
    const auto diff = std::to_string(operation.balanceDiff);
    const auto price = std::to_string(operation.price);
    const char* type = operation.type == domain::OperationType::FillInBalance
        ? "FILL_IN_BALANCE" : "DEBIT_THE_ACCOUNT";

    query(
        "UPDATE privilege SET balance = balance + $2 WHERE id = $1",
        {accountId.c_str(), diff.c_str()}
    );

    query(
        "INSERT INTO privilege_history "
        "(privilege_id, ticket_uid, balance_diff, operation_type, purchase_price) "
        "VALUES ($1, $2, $3, $4, $5)",
        {accountId.c_str(), ticketUid.c_str(), diff.c_str(), type, price.c_str()}
    );
}

void PostgresRepository::update(
    const std::string& username,
    const std::string& ticketUid,
    bool createAccount,
    const Change& change
) {
    checkConnection();
    query("BEGIN");

    try {
        if (createAccount) {
            query(
                "INSERT INTO privilege (username) VALUES ($1) "
                "ON CONFLICT (username) DO NOTHING",
                {username.c_str()}
            );
        }

        const auto result = query(
            "SELECT id, balance, status FROM privilege WHERE username = $1 FOR UPDATE",
            {username.c_str()}
        );

        if (PQntuples(result.get()) == 1) {
            const std::string accountId = PQgetvalue(result.get(), 0, 0);
            const domain::Privilege account{
                std::stoi(PQgetvalue(result.get(), 0, 1)),
                PQgetvalue(result.get(), 0, 2)
            };

            const auto operations = findOperations(accountId, ticketUid);
            const auto operation = change(account, operations);

            if (operation) saveOperation(accountId, ticketUid, *operation);
        }

        query("COMMIT");
    } catch (...) {
        PQclear(PQexec(connection_.get(), "ROLLBACK"));
        throw;
    }
}

void PostgresRepository::checkHealth() {
    checkConnection();
    query(
        "SELECT p.balance, h.purchase_price FROM privilege p "
        "JOIN privilege_history h ON p.id = h.privilege_id LIMIT 0"
    );
}

}
