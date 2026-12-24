module;

#include <optional>
#include <string>
#include <vector>

export module app.ticket_repository;

import domain.ticket;

export namespace app {

    class TicketRepository {
    public:
        virtual ~TicketRepository() = default;

        virtual std::vector<domain::Ticket> findByUser(
            const std::string& username
        ) = 0;
        virtual std::optional<domain::Ticket> findByUid(
            const std::string& username,
            const std::string& ticketUid
        ) = 0;
        virtual bool tryCreate(const domain::Ticket& ticket) = 0;
        virtual bool cancel(
            const std::string& username,
            const std::string& ticketUid
        ) = 0;
        virtual void checkHealth() = 0;
    };

}
