module;

#include <cstdint>
#include <string>
#include <vector>

export module domain.gateway;

export namespace domain {

    struct Flight {
        std::string flightNumber;
        std::string fromAirport;
        std::string toAirport;
        std::string date;
        int price;
    };

    struct FlightPage {
        int page;
        std::int64_t totalElements;
        std::vector<Flight> items;
    };

    struct Ticket {
        std::string ticketUid;
        std::string flightNumber;
        int price;
        std::string status;
    };

    struct TicketDetails {
        Ticket ticket;
        Flight flight;
    };

    struct Privilege {
        int balance;
        std::string status;
    };

    struct HistoryEntry {
        std::string date;
        std::string ticketUid;
        int balanceDiff;
        std::string operationType;
    };

    struct PrivilegeInfo {
        Privilege privilege;
        std::vector<HistoryEntry> history;
    };

    struct UserInfo {
        std::vector<TicketDetails> tickets;
        Privilege privilege;
    };

    struct Settlement {
        int paidByBonuses;
        Privilege privilege;
    };

    struct PurchaseResult {
        TicketDetails details;
        int paidByMoney;
        int paidByBonuses;
        Privilege privilege;
    };

}
