#include <gtest/gtest.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

import domain.gateway;
import app.flight_client;
import app.ticket_client;
import app.bonus_client;
import app.errors;
import app.gateway_service;

namespace {

const std::string uid = "049161bb-badd-4fa8-9d90-87c9a82b0668";
const std::string user = "Test Max";
const domain::Flight flight{
    "AFL031", "Санкт-Петербург Пулково", "Москва Шереметьево", "2021-10-08T17:00:00Z", 1500
};
const domain::Ticket ticket{uid, "AFL031", 1500, "PAID"};
const app::Purchase purchase{"AFL031", 1500, false};

class FakeFlightClient final : public app::FlightClient {
public:
    std::vector<domain::Flight> routes{flight};
    std::vector<std::string> requested;
    int lookups = 0;
    int reads = 0;

    domain::FlightPage listFlights(int page, int size) override {
        return {page, static_cast<int>(routes.size()), routes};
    }

    std::optional<domain::Flight> getFlight(const std::string& number) override {
        ++reads;
        for (const auto& route : routes) {
            if (route.flightNumber == number) return route;
        }
        return std::nullopt;
    }

    std::vector<domain::Flight> lookupFlights(
        const std::vector<std::string>& numbers
    ) override {
        ++lookups;
        requested = numbers;
        return routes;
    }
};

class FakeTicketClient final : public app::TicketClient {
public:
    std::vector<domain::Ticket> items;
    std::vector<std::string> writes;
    bool reject = false;
    bool cancelFound = true;
    int timeouts = 0;
    int reads = 0;
    int cancellations = 0;

    std::vector<domain::Ticket> listTickets(const std::string& username) override {
        EXPECT_EQ(username, user);
        return items;
    }

    std::optional<domain::Ticket> getTicket(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        ++reads;
        EXPECT_EQ(username, user);
        EXPECT_EQ(ticketUid, uid);
        if (items.empty()) return std::nullopt;
        return items.front();
    }

    domain::Ticket putTicket(
        const std::string& username,
        const std::string& ticketUid,
        const std::string& number,
        int price
    ) override {
        EXPECT_EQ(username, user);
        writes.push_back(ticketUid);
        if (reject) throw app::TicketRejected("Rejected");
        if (timeouts-- > 0) throw app::Unavailable("Timeout");
        return {ticketUid, number, price, "PAID"};
    }

    bool cancelTicket(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        EXPECT_EQ(username, user);
        EXPECT_EQ(ticketUid, uid);
        ++cancellations;
        return cancelFound;
    }
};

class FakeBonusClient final : public app::BonusClient {
public:
    domain::Settlement payment{0, {150, "BRONZE"}};
    std::vector<std::string> payments;
    std::vector<std::string> reversals;
    int applyTimeouts = 0;
    int reverseTimeouts = 0;
    bool found = true;
    bool usedBalance = false;

    domain::PrivilegeInfo getPrivilege(const std::string& username) override {
        EXPECT_EQ(username, user);
        return {payment.privilege, {{"2021-10-08T17:00:00Z", uid, 150, "FILL_IN_BALANCE"}}};
    }

    domain::Settlement applyBonus(
        const std::string& username,
        const std::string& ticketUid,
        int price,
        bool paidFromBalance
    ) override {
        EXPECT_EQ(username, user);
        EXPECT_EQ(price, 1500);
        payments.push_back(ticketUid);
        usedBalance = paidFromBalance;
        if (applyTimeouts-- > 0) throw app::Unavailable("Timeout");
        return payment;
    }

    bool reverseBonus(
        const std::string& username,
        const std::string& ticketUid
    ) override {
        EXPECT_EQ(username, user);
        reversals.push_back(ticketUid);
        if (reverseTimeouts-- > 0) throw app::Unavailable("Timeout");
        return found;
    }
};

class GatewayServiceTest : public testing::Test {
protected:
    FakeFlightClient flights;
    FakeTicketClient tickets;
    FakeBonusClient bonus;
    int generated = 0;
    app::GatewayService service{flights, tickets, bonus, [this] {
        ++generated;
        return uid;
    }};
};

TEST_F(GatewayServiceTest, ValidatesPagination) {
    EXPECT_EQ(service.listFlights(0, 10).page, 1);
    EXPECT_THROW(service.listFlights(-1, 10), app::ValidationError);
    EXPECT_THROW(service.listFlights(1, 0), app::ValidationError);
    EXPECT_THROW(service.listFlights(1, 101), app::ValidationError);
}

TEST_F(GatewayServiceTest, InvalidUserOrUidStopsBeforeCallingServices) {
    EXPECT_THROW(service.listTickets(" "), app::ValidationError);
    EXPECT_THROW(service.getPrivilege(std::string(81, 'x')), app::ValidationError);
    EXPECT_THROW(service.getTicket(user, "bad"), app::ValidationError);
    EXPECT_THROW(service.cancelTicket("", uid), app::ValidationError);
    EXPECT_THROW(service.buyTicket("", purchase), app::ValidationError);
    EXPECT_EQ(tickets.reads, 0);
    EXPECT_EQ(tickets.cancellations, 0);
    EXPECT_EQ(flights.reads, 0);
}

TEST_F(GatewayServiceTest, EmptyListSkipsFlightLookup) {
    const auto info = service.getUserInfo(user);
    EXPECT_TRUE(info.tickets.empty());
    EXPECT_EQ(info.privilege.balance, 150);
    EXPECT_EQ(flights.lookups, 0);
    EXPECT_EQ(service.getPrivilege(user).history.size(), 1);
}

TEST_F(GatewayServiceTest, AggregatesByNumberOnceAndPreservesOrderAndOriginalPrices) {
    flights.routes.push_back({"AFL032", "B", "A", "2021-10-09T17:00:00Z", 3000});
    tickets.items = {
        {"first", "AFL032", 1250, "CANCELED"},
        ticket,
        {"last", "AFL032", 1000, "PAID"}
    };

    const auto info = service.getUserInfo(user);
    ASSERT_EQ(info.tickets.size(), 3);
    EXPECT_EQ(info.tickets[0].ticket.price, 1250);
    EXPECT_EQ(info.tickets[0].ticket.status, "CANCELED");
    EXPECT_EQ(info.tickets[0].flight.fromAirport, "B");
    EXPECT_EQ(info.tickets[1].flight.fromAirport, flight.fromAirport);
    EXPECT_EQ(info.tickets[2].ticket.ticketUid, "last");
    EXPECT_EQ(flights.lookups, 1);
    EXPECT_EQ(flights.requested.size(), 2);
    EXPECT_EQ(flights.reads, 0);
}

TEST_F(GatewayServiceTest, UnknownTicketSkipsFlightLookup) {
    EXPECT_FALSE(service.getTicket(user, uid));
    EXPECT_EQ(flights.reads, 0);
}

TEST_F(GatewayServiceTest, MissingFlightForExistingTicketIsAnError) {
    tickets.items = {ticket};
    flights.routes.clear();
    EXPECT_THROW(service.getTicket(user, uid), app::InvalidResponse);
    EXPECT_THROW(service.listTickets(user), app::InvalidResponse);
}

TEST_F(GatewayServiceTest, RejectsInvalidPurchaseBeforeWrites) {
    EXPECT_THROW(service.buyTicket(user, {"UNKNOWN", 1500, false}), app::ValidationError);
    EXPECT_THROW(service.buyTicket(user, {"AFL031", 100, true}), app::ValidationError);
    EXPECT_THROW(service.buyTicket(user, {"", 0, true}), app::ValidationError);
    EXPECT_THROW(service.buyTicket(user, {"AFL031", -1, false}), app::ValidationError);
    EXPECT_TRUE(tickets.writes.empty());
    EXPECT_TRUE(bonus.payments.empty());
    EXPECT_EQ(generated, 0);
}

TEST_F(GatewayServiceTest, PurchasesForMoneyWithOneUid) {
    const auto result = service.buyTicket(user, purchase);
    EXPECT_EQ(result.details.ticket.ticketUid, uid);
    EXPECT_EQ(result.details.flight.toAirport, flight.toAirport);
    EXPECT_EQ(result.paidByMoney, 1500);
    EXPECT_EQ(result.paidByBonuses, 0);
    EXPECT_EQ(result.privilege.balance, 150);
    EXPECT_FALSE(bonus.usedBalance);
    EXPECT_EQ(bonus.payments, std::vector<std::string>{uid});
    EXPECT_EQ(tickets.writes, bonus.payments);
}

TEST_F(GatewayServiceTest, SeparatesBonusesFromMoneyAndKeepsFullPrice) {
    bonus.payment = {500, {0, "GOLD"}};
    const auto result = service.buyTicket(user, {"AFL031", 1500, true});
    EXPECT_TRUE(bonus.usedBalance);
    EXPECT_EQ(result.paidByMoney, 1000);
    EXPECT_EQ(result.paidByBonuses, 500);
    EXPECT_EQ(result.details.ticket.price, 1500);
    EXPECT_EQ(result.privilege.status, "GOLD");
}

TEST_F(GatewayServiceTest, FailedBonusDoesNotCreateTicket) {
    bonus.applyTimeouts = 2;
    EXPECT_THROW(service.buyTicket(user, purchase), app::Unavailable);
    EXPECT_EQ(bonus.payments, (std::vector<std::string>{uid, uid}));
    EXPECT_TRUE(tickets.writes.empty());
}

TEST_F(GatewayServiceTest, ConfirmedRejectionCompensatesBonus) {
    tickets.reject = true;
    EXPECT_THROW(service.buyTicket(user, purchase), app::TicketRejected);
    EXPECT_EQ(bonus.reversals, std::vector<std::string>{uid});
}

TEST_F(GatewayServiceTest, RetriesWithSameUidAndResolvesLostTicketResponse) {
    tickets.timeouts = 2;
    tickets.items = {ticket};
    EXPECT_EQ(service.buyTicket(user, purchase).details.ticket.ticketUid, uid);
    EXPECT_EQ(generated, 1);
    EXPECT_EQ(tickets.writes, (std::vector<std::string>{uid, uid}));
    EXPECT_EQ(tickets.reads, 1);
    EXPECT_EQ(bonus.payments.size(), 1);
    EXPECT_TRUE(bonus.reversals.empty());
}

TEST_F(GatewayServiceTest, DoesNotReverseUnconfirmedWriteOnTimeout) {
    tickets.timeouts = 2;
    EXPECT_THROW(service.buyTicket(user, purchase), app::Unavailable);
    EXPECT_EQ(tickets.reads, 1);
    EXPECT_TRUE(bonus.reversals.empty());
}

TEST_F(GatewayServiceTest, ForeignTicketCannotReverseBonus) {
    tickets.cancelFound = false;
    EXPECT_FALSE(service.cancelTicket(user, uid));
    EXPECT_TRUE(bonus.reversals.empty());
}

TEST_F(GatewayServiceTest, RetriesRefundWithoutRepeatingTicketCancellation) {
    bonus.reverseTimeouts = 1;
    EXPECT_TRUE(service.cancelTicket(user, uid));
    EXPECT_EQ(tickets.cancellations, 1);
    EXPECT_EQ(bonus.reversals, (std::vector<std::string>{uid, uid}));
}

TEST_F(GatewayServiceTest, IncompleteRefundIsNotReportedAsSuccess) {
    bonus.found = false;
    EXPECT_THROW(service.cancelTicket(user, uid), app::InvalidResponse);
}

}
