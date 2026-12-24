module;

#include <cctype>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

export module app.bonus_service;

import domain.bonus;
import app.bonus_repository;

export namespace app {

    struct Purchase {
        int price;
        bool paidFromBalance;
    };

    struct Settlement {
        int paidByBonuses;
        domain::Privilege privilege;
        bool created;
    };

    class ValidationError : public std::invalid_argument {
    public:
        ValidationError(const std::string& field, const std::string& message)
            : std::invalid_argument(message), field(field) {}

        std::string field;
    };

    class BonusConflict : public std::logic_error {
    public:
        using std::logic_error::logic_error;
    };

    class BonusService {
    public:
        explicit BonusService(BonusRepository& repository)
            : repository_(repository) {}

        domain::PrivilegeInfo getPrivilege(const std::string& username) {
            validateText(username, "X-User-Name", 80);
            return repository_.findByUser(username);
        }

        Settlement applyBonus(
            const std::string& username,
            const std::string& ticketUid,
            const Purchase& purchase
        ) {
            validateText(username, "X-User-Name", 80);

            if (purchase.price < 0) {
                throw ValidationError("price", "Must be non-negative");
            }

            Settlement result{};
            repository_.update(username, normalizeUid(ticketUid), true, [&](
                const domain::Privilege& account,
                const std::vector<domain::Operation>& operations
            ) -> std::optional<domain::Operation> {
                if (!operations.empty()) {
                    const auto& original = operations.front();
                    const bool debit = original.type == domain::OperationType::DebitTheAccount;

                    if (operations.size() > 1 || original.price != purchase.price ||
                        debit != purchase.paidFromBalance) {
                        throw BonusConflict("Conflicting or reversed bonus operation");
                    }

                    result = {original.paidByBonuses(), account, false};
                    return std::nullopt;
                }

                const auto operation = account.purchase(purchase.price, purchase.paidFromBalance);
                checkBalance(account, operation);

                result = {operation.paidByBonuses(), account, true};
                result.privilege.balance += operation.balanceDiff;
                return operation;
            });

            return result;
        }

        bool reverseBonus(
            const std::string& username,
            const std::string& ticketUid
        ) {
            validateText(username, "X-User-Name", 80);
            bool found = false;

            repository_.update(username, normalizeUid(ticketUid), false, [&](
                const domain::Privilege& account,
                const std::vector<domain::Operation>& operations
            ) -> std::optional<domain::Operation> {
                if (operations.empty()) return std::nullopt;

                found = true;
                if (operations.size() > 1) return std::nullopt;

                const auto operation = account.reverse(operations.front());
                checkBalance(account, operation);
                return operation;
            });

            return found;
        }

        void checkHealth() {
            repository_.checkHealth();
        }

    private:
        BonusRepository& repository_;

        static void checkBalance(
            const domain::Privilege& account,
            const domain::Operation& operation
        ) {
            if (operation.balanceDiff > std::numeric_limits<int>::max() - account.balance) {
                throw BonusConflict("Balance limit exceeded");
            }
        }

        static void validateText(
            const std::string& value,
            const std::string& field,
            int maxLength
        ) {
            if (value.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
                value.find('\0') != std::string::npos) {
                throw ValidationError(field, "Must not be blank");
            }

            int length = 0;
            for (unsigned char byte : value) {
                if ((byte & 0xC0) != 0x80) ++length;
            }

            if (length > maxLength) {
                throw ValidationError(field, "Value is too long");
            }
        }

        static std::string normalizeUid(std::string uid) {
            if (uid.size() != 36) {
                throw ValidationError("ticketUid", "Expected a UUID");
            }

            for (std::size_t i = 0; i < uid.size(); ++i) {
                const auto character = static_cast<unsigned char>(uid[i]);
                const bool separator = i == 8 || i == 13 || i == 18 || i == 23;

                if (separator ? character != '-' : !std::isxdigit(character)) {
                    throw ValidationError("ticketUid", "Expected a UUID");
                }

                uid[i] = static_cast<char>(std::tolower(character));
            }

            return uid;
        }
    };

}
