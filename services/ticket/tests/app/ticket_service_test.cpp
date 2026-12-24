#include <gtest/gtest.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

import domain.ticket;
import app.ticket_repository;
import app.ticket_service;

namespace {

class FakeTicketRepository final : public app::TicketRepository {
public:
    std::vector<domain::Ticket> tickets;
    bool available = true;

    std::vector<domain::Ticket> findByUser(
        const std::string& username
    ) override {
        std::vector<domain::Ticket> result;

        for (const auto& ticket : tickets) {
            if (ticket.username == username) result.push_back(ticket);
        }

        return result;
    }

    std::optional<domain::Ticket> findByUid(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        for (const auto& ticket : tickets) {
            if (ticket.username == username && ticket.ticketUid == ticketUid) {
                return ticket;
            }
        }

        return std::nullopt;
    }

    bool tryCreate(const domain::Ticket& ticket) override {
        for (const auto& existing : tickets) {
            if (existing.ticketUid == ticket.ticketUid) return false;
        }

        tickets.push_back(ticket);
        return true;
    }

    bool cancel(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        for (auto& ticket : tickets) {
            if (ticket.username == username && ticket.ticketUid == ticketUid) {
                ticket.status = domain::TicketStatus::Canceled;
                return true;
            }
        }

        return false;
    }

    void checkHealth() override {
        if (!available) throw std::runtime_error("Database unavailable");
    }
};

class TicketServiceTest : public testing::Test {
protected:
    FakeTicketRepository repository;
    app::TicketService service{repository};
    const std::string uid = "049161bb-badd-4fa8-9d90-87c9a82b0668";
    const std::string secondUid = "dde60323-44e5-49a4-b347-11f98236ce93";
    const app::TicketCreate data{"AFL031", 1500};
};

TEST_F(TicketServiceTest, CreatesPaidTicketWithFullPrice) {
    const auto result = service.putTicket("Test Max", uid, data);

    EXPECT_TRUE(result.created);
    EXPECT_EQ(result.ticket.ticketUid, uid);
    EXPECT_EQ(result.ticket.username, "Test Max");
    EXPECT_EQ(result.ticket.flightNumber, "AFL031");
    EXPECT_EQ(result.ticket.price, 1500);
    EXPECT_EQ(result.ticket.status, domain::TicketStatus::Paid);
}

TEST_F(TicketServiceTest, RepeatedPutReturnsSameTicket) {
    service.putTicket("Max", uid, data);
    const auto result = service.putTicket(
        "Max", "049161BB-BADD-4FA8-9D90-87C9A82B0668", data
    );

    EXPECT_FALSE(result.created);
    EXPECT_EQ(result.ticket.ticketUid, uid);
    EXPECT_EQ(repository.tickets.size(), 1);
}

TEST_F(TicketServiceTest, RejectsConflictingPutWithoutOverwritingTicket) {
    service.putTicket("Max", uid, data);

    EXPECT_THROW(service.putTicket("Other", uid, data), app::TicketConflict);
    EXPECT_THROW(service.putTicket("Max", uid, {"AFL032", 1500}), app::TicketConflict);
    EXPECT_THROW(service.putTicket("Max", uid, {"AFL031", 100}), app::TicketConflict);

    ASSERT_EQ(repository.tickets.size(), 1);
    EXPECT_EQ(repository.tickets.front().price, 1500);
    EXPECT_EQ(repository.tickets.front().flightNumber, "AFL031");
    EXPECT_EQ(repository.tickets.front().username, "Max");
}

TEST_F(TicketServiceTest, ListsOnlyOwnTicketsIncludingCanceled) {
    service.putTicket("Max", uid, data);
    service.putTicket("Other", secondUid, data);
    service.cancelTicket("Max", uid);

    const auto tickets = service.listTickets("Max");
    ASSERT_EQ(tickets.size(), 1);
    EXPECT_EQ(tickets.front().ticketUid, uid);
    EXPECT_EQ(tickets.front().status, domain::TicketStatus::Canceled);
    EXPECT_TRUE(service.listTickets("Unknown").empty());
}

TEST_F(TicketServiceTest, CannotReadOrCancelAnotherUsersTicket) {
    service.putTicket("Max", uid, data);

    EXPECT_FALSE(service.getTicket("Other", uid));
    EXPECT_FALSE(service.cancelTicket("Other", uid));
    const auto ticket = service.getTicket("Max", uid);
    ASSERT_TRUE(ticket);
    EXPECT_EQ(ticket->status, domain::TicketStatus::Paid);
}

TEST_F(TicketServiceTest, MissingTicketIsNotFound) {
    EXPECT_FALSE(service.getTicket("Max", uid));
    EXPECT_FALSE(service.cancelTicket("Max", uid));
}

TEST_F(TicketServiceTest, RepeatedCancelSucceedsAndPutDoesNotRestoreTicket) {
    service.putTicket("Max", uid, data);

    EXPECT_TRUE(service.cancelTicket("Max", uid));
    EXPECT_TRUE(service.cancelTicket("Max", uid));
    const auto result = service.putTicket("Max", uid, data);
    EXPECT_FALSE(result.created);
    EXPECT_EQ(result.ticket.status, domain::TicketStatus::Canceled);
    EXPECT_EQ(repository.tickets.size(), 1);
}

TEST_F(TicketServiceTest, RejectsInvalidUsernames) {
    EXPECT_THROW(service.listTickets(""), app::ValidationError);
    EXPECT_THROW(service.getTicket(" \t", uid), app::ValidationError);
    EXPECT_THROW(service.putTicket(std::string(81, 'X'), uid, data), app::ValidationError);
    EXPECT_THROW(service.cancelTicket("", uid), app::ValidationError);
    EXPECT_TRUE(repository.tickets.empty());
}

TEST_F(TicketServiceTest, RejectsInvalidUids) {
    EXPECT_THROW(service.getTicket("Max", "invalid"), app::ValidationError);
    EXPECT_THROW(service.putTicket("Max", std::string(36, 'a'), data), app::ValidationError);
    EXPECT_THROW(service.cancelTicket("Max", "Z" + uid.substr(1)), app::ValidationError);
    EXPECT_TRUE(repository.tickets.empty());
}

TEST_F(TicketServiceTest, RejectsInvalidFlightNumberOrPrice) {
    EXPECT_THROW(service.putTicket("Max", uid, {"", 100}), app::ValidationError);
    EXPECT_THROW(service.putTicket("Max", uid, {std::string(21, 'A'), 0}), app::ValidationError);
    EXPECT_THROW(service.putTicket("Max", uid, {"AFL031", -1}), app::ValidationError);
    EXPECT_TRUE(repository.tickets.empty());
}

TEST_F(TicketServiceTest, AllowsZeroPriceAndBoundaryLengths) {
    const auto result = service.putTicket(
        std::string(80, 'X'), uid, {std::string(20, 'A'), 0}
    );

    EXPECT_TRUE(result.created);
    EXPECT_EQ(result.ticket.price, 0);
}

TEST_F(TicketServiceTest, ChecksRepositoryReadiness) {
    EXPECT_NO_THROW(service.checkHealth());
    repository.available = false;
    EXPECT_THROW(service.checkHealth(), std::runtime_error);
}

}
