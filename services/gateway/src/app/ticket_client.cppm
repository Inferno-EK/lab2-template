module;

#include <optional>
#include <string>
#include <vector>

export module app.ticket_client;

import domain.gateway;

export namespace app {

    class TicketClient {
    public:
        virtual ~TicketClient() = default;

        virtual std::vector<domain::Ticket> listTickets(
            const std::string& username
        ) = 0;
        virtual std::optional<domain::Ticket> getTicket(
            const std::string& username,
            const std::string& ticketUid
        ) = 0;
        virtual domain::Ticket putTicket(
            const std::string& username,
            const std::string& ticketUid,
            const std::string& flightNumber,
            int price
        ) = 0;
        virtual bool cancelTicket(
            const std::string& username,
            const std::string& ticketUid
        ) = 0;
    };

}
