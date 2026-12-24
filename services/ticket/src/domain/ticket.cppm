module;

#include <string>

export module domain.ticket;

export namespace domain {

    enum class TicketStatus {
        Paid,
        Canceled
    };

    struct Ticket {
        std::string ticketUid;
        std::string username;
        std::string flightNumber;
        int price;
        TicketStatus status;
    };

}
