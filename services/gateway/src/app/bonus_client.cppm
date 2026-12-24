module;

#include <string>

export module app.bonus_client;

import domain.gateway;

export namespace app {

    class BonusClient {
    public:
        virtual ~BonusClient() = default;

        virtual domain::PrivilegeInfo getPrivilege(const std::string& username) = 0;
        virtual domain::Settlement applyBonus(
            const std::string& username,
            const std::string& ticketUid,
            int price,
            bool paidFromBalance
        ) = 0;
        virtual bool reverseBonus(
            const std::string& username,
            const std::string& ticketUid
        ) = 0;
    };

}
