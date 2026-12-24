module;

#include <functional>
#include <optional>
#include <string>
#include <vector>

export module app.bonus_repository;

import domain.bonus;

export namespace app {

    class BonusRepository {
    public:
        virtual ~BonusRepository() = default;

        using Change = std::function<std::optional<domain::Operation>(
            const domain::Privilege&,
            const std::vector<domain::Operation>&
        )>;

        virtual domain::PrivilegeInfo findByUser(const std::string& username) = 0;

        // Под блокировкой счёта передаём историю одного билета.
        // Если change возвращает nullopt, баланс и историю не меняем.
        virtual void update(
            const std::string& username,
            const std::string& ticketUid,
            bool createAccount,
            const Change& change
        ) = 0;

        virtual void checkHealth() = 0;
    };

}
