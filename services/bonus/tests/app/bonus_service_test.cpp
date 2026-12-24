#include <gtest/gtest.h>

#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

import domain.bonus;
import app.bonus_repository;
import app.bonus_service;

namespace {

class FakeBonusRepository final : public app::BonusRepository {
public:
    std::map<std::string, domain::PrivilegeInfo> accounts;
    std::map<std::string, std::map<std::string, std::vector<domain::Operation>>> operations;
    bool available = true;

    domain::PrivilegeInfo findByUser(const std::string& username) override {
        const auto it = accounts.find(username);
        if (it == accounts.end()) return {};
        return it->second;
    }

    void update(
        const std::string& username,
        const std::string& ticketUid,
        bool createAccount,
        const Change& change
    ) override {
        if (!createAccount && !accounts.contains(username)) return;

        auto& info = accounts[username];
        auto& records = operations[username][ticketUid];
        const auto operation = change(info.privilege, records);
        if (!operation) return;

        records.push_back(*operation);
        info.privilege.balance += operation->balanceDiff;
        info.history.push_back({
            "2021-10-08T17:00:00Z", ticketUid, operation->balanceDiff, operation->type
        });
    }

    void checkHealth() override {
        if (!available) throw std::runtime_error("Database unavailable");
    }
};

class BonusServiceTest : public testing::Test {
protected:
    FakeBonusRepository repository;
    app::BonusService service{repository};
    const std::string uid = "049161bb-badd-4fa8-9d90-87c9a82b0668";
    const std::string secondUid = "dde60323-44e5-49a4-b347-11f98236ce93";
    const app::Purchase purchase{1500, false};
};

TEST_F(BonusServiceTest, NewUserHasEmptyBronzeAccountWithoutInsert) {
    const auto info = service.getPrivilege("Test Max");
    EXPECT_EQ(info.privilege.balance, 0);
    EXPECT_EQ(info.privilege.status, "BRONZE");
    EXPECT_TRUE(info.history.empty());
    EXPECT_TRUE(repository.accounts.empty());
}

TEST_F(BonusServiceTest, CreditsTenPercentAndPreservesStatus) {
    repository.accounts["Max"].privilege = {30, "GOLD"};
    const auto result = service.applyBonus("Max", uid, {1509, false});

    EXPECT_TRUE(result.created);
    EXPECT_EQ(result.paidByBonuses, 0);
    EXPECT_EQ(result.privilege.balance, 180);
    EXPECT_EQ(result.privilege.status, "GOLD");

    const auto info = service.getPrivilege("Max");
    ASSERT_EQ(info.history.size(), 1);
    EXPECT_EQ(info.history.front().ticketUid, uid);
    EXPECT_EQ(info.history.front().type, domain::OperationType::FillInBalance);
    EXPECT_EQ(info.history.front().balanceDiff, 150);
}

TEST_F(BonusServiceTest, PartiallyPaysFromBalanceAndRefundsOnce) {
    repository.accounts["Max"].privilege.balance = 500;
    const auto result = service.applyBonus("Max", uid, {1500, true});

    EXPECT_EQ(result.paidByBonuses, 500);
    EXPECT_EQ(result.privilege.balance, 0);
    EXPECT_TRUE(service.reverseBonus("Max", uid));
    EXPECT_TRUE(service.reverseBonus("Max", uid));

    const auto info = service.getPrivilege("Max");
    EXPECT_EQ(info.privilege.balance, 500);
    ASSERT_EQ(info.history.size(), 2);
    EXPECT_EQ(info.history.front().type, domain::OperationType::DebitTheAccount);
    EXPECT_EQ(info.history.front().balanceDiff, -500);
    EXPECT_EQ(info.history.back().type, domain::OperationType::FillInBalance);
    EXPECT_EQ(info.history.back().balanceDiff, 500);
}

TEST_F(BonusServiceTest, NeverSpendsMoreThanPrice) {
    repository.accounts["Max"].privilege.balance = 2000;
    const auto result = service.applyBonus("Max", uid, {1500, true});
    EXPECT_EQ(result.paidByBonuses, 1500);
    EXPECT_EQ(result.privilege.balance, 500);
}

TEST_F(BonusServiceTest, ZeroDebitDoesNotEarnPoints) {
    const auto result = service.applyBonus("Max", uid, {1500, true});
    EXPECT_EQ(result.paidByBonuses, 0);
    EXPECT_EQ(result.privilege.balance, 0);
    EXPECT_TRUE(service.reverseBonus("Max", uid));

    const auto info = service.getPrivilege("Max");
    ASSERT_EQ(info.history.size(), 2);
    EXPECT_EQ(info.history.front().type, domain::OperationType::DebitTheAccount);
    EXPECT_EQ(info.history.back().type, domain::OperationType::FillInBalance);
    EXPECT_EQ(info.privilege.balance, 0);
}

TEST_F(BonusServiceTest, ReversesOnlyRemainingPoints) {
    service.applyBonus("Max", uid, purchase);
    service.applyBonus("Max", secondUid, {110, true});
    EXPECT_TRUE(service.reverseBonus("Max", uid));

    const auto info = service.getPrivilege("Max");
    EXPECT_EQ(info.privilege.balance, 0);
    ASSERT_EQ(info.history.size(), 3);
    EXPECT_EQ(info.history.back().balanceDiff, -40);
    EXPECT_EQ(info.history.back().type, domain::OperationType::DebitTheAccount);
}

TEST_F(BonusServiceTest, RepeatedPurchaseDoesNotCreditTwice) {
    service.applyBonus("Max", uid, purchase);
    const auto result = service.applyBonus(
        "Max", "049161BB-BADD-4FA8-9D90-87C9A82B0668", purchase
    );

    EXPECT_FALSE(result.created);
    EXPECT_EQ(result.privilege.balance, 150);
    EXPECT_EQ(service.getPrivilege("Max").history.size(), 1);
}

TEST_F(BonusServiceTest, RepeatedDebitReturnsOriginalPaymentAndCurrentBalance) {
    repository.accounts["Max"].privilege.balance = 200;
    service.applyBonus("Max", uid, {1500, true});
    service.applyBonus("Max", secondUid, purchase);

    const auto result = service.applyBonus("Max", uid, {1500, true});
    EXPECT_FALSE(result.created);
    EXPECT_EQ(result.paidByBonuses, 200);
    EXPECT_EQ(result.privilege.balance, 150);
    EXPECT_EQ(service.getPrivilege("Max").history.size(), 2);
}

TEST_F(BonusServiceTest, RejectsChangedPriceOrPaymentMode) {
    service.applyBonus("Max", uid, purchase);
    EXPECT_THROW(service.applyBonus("Max", uid, {1501, false}), app::BonusConflict);
    EXPECT_THROW(service.applyBonus("Max", uid, {1500, true}), app::BonusConflict);
    EXPECT_EQ(service.getPrivilege("Max").privilege.balance, 150);
    EXPECT_EQ(service.getPrivilege("Max").history.size(), 1);
}

TEST_F(BonusServiceTest, CannotApplyAfterReversal) {
    service.applyBonus("Max", uid, purchase);
    EXPECT_TRUE(service.reverseBonus("Max", uid));
    EXPECT_THROW(service.applyBonus("Max", uid, purchase), app::BonusConflict);
    EXPECT_EQ(service.getPrivilege("Max").privilege.balance, 0);
    EXPECT_EQ(service.getPrivilege("Max").history.size(), 2);
}

TEST_F(BonusServiceTest, IgnoresMissingAndForeignOperations) {
    service.applyBonus("Max", uid, purchase);
    EXPECT_FALSE(service.reverseBonus("Max", secondUid));
    EXPECT_FALSE(service.reverseBonus("Other", uid));
    EXPECT_TRUE(service.getPrivilege("Other").history.empty());
    EXPECT_EQ(service.getPrivilege("Max").privilege.balance, 150);
    EXPECT_EQ(repository.accounts.size(), 1);
}

TEST_F(BonusServiceTest, RejectsInvalidInputBeforeWriting) {
    EXPECT_THROW(service.getPrivilege(" \t"), app::ValidationError);
    EXPECT_THROW(service.reverseBonus("", uid), app::ValidationError);
    EXPECT_THROW(service.applyBonus(std::string(81, 'X'), uid, purchase), app::ValidationError);
    EXPECT_THROW(service.applyBonus("Max", "bad", purchase), app::ValidationError);
    EXPECT_THROW(service.reverseBonus("Max", "Z" + uid.substr(1)), app::ValidationError);
    EXPECT_THROW(service.applyBonus("Max", uid, {-1, true}), app::ValidationError);
    EXPECT_TRUE(repository.accounts.empty());
}

TEST_F(BonusServiceTest, RejectsBalanceOverflowBeforeWriting) {
    repository.accounts["Max"].privilege.balance = std::numeric_limits<int>::max();
    EXPECT_THROW(service.applyBonus("Max", uid, purchase), app::BonusConflict);
    EXPECT_TRUE(service.getPrivilege("Max").history.empty());
}

TEST_F(BonusServiceTest, ChecksRepositoryReadiness) {
    EXPECT_NO_THROW(service.checkHealth());
    repository.available = false;
    EXPECT_THROW(service.checkHealth(), std::runtime_error);
}

}
