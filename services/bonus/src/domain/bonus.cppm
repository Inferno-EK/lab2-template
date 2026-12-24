module;

#include <algorithm>
#include <string>
#include <vector>

export module domain.bonus;

export namespace domain {

    enum class OperationType {
        FillInBalance,
        DebitTheAccount
    };

    struct Operation {
        int price;
        int balanceDiff;
        OperationType type;

        int paidByBonuses() const {
            return type == OperationType::DebitTheAccount ? -balanceDiff : 0;
        }
    };

    struct Privilege {
        int balance = 0;
        std::string status = "BRONZE";

        Operation purchase(int price, bool paidFromBalance) const {
            if (paidFromBalance) {
                return {price, -std::min(balance, price), OperationType::DebitTheAccount};
            }

            return {price, price / 10, OperationType::FillInBalance};
        }

        Operation reverse(const Operation& original) const {
            if (original.type == OperationType::DebitTheAccount) {
                return {original.price, -original.balanceDiff, OperationType::FillInBalance};
            }

            return {
                original.price,
                -std::min(balance, original.balanceDiff),
                OperationType::DebitTheAccount
            };
        }
    };

    struct HistoryEntry {
        std::string date;
        std::string ticketUid;
        int balanceDiff;
        OperationType type;
    };

    struct PrivilegeInfo {
        Privilege privilege;
        std::vector<HistoryEntry> history;
    };

}
