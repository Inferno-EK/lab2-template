module;

#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

export module app.gateway_service;

import domain.gateway;
import app.errors;
import app.flight_client;
import app.ticket_client;
import app.bonus_client;

namespace {

template <typename Request>
auto retryOnce(Request request) {
    try {
        return request();
    } catch (const app::Unavailable&) {
        return request();
    }
}

}

export namespace app {

    struct Purchase {
        std::string flightNumber;
        int price;
        bool paidFromBalance;
    };

    class GatewayService {
    public:
        GatewayService(
            FlightClient& flights,
            TicketClient& tickets,
            BonusClient& bonus,
            std::function<std::string()> newTicketUid
        )
            : flights_(flights),
              tickets_(tickets),
              bonus_(bonus),
              newTicketUid_(std::move(newTicketUid)) {}

        domain::FlightPage listFlights(int page, int size) {
            if (page < 0) {
                throw ValidationError("page", "Must be non-negative");
            }

            if (size < 1 || size > 100) {
                throw ValidationError("size", "Must be between 1 and 100");
            }

            return flights_.listFlights(page == 0 ? 1 : page, size);
        }

        domain::PrivilegeInfo getPrivilege(const std::string& username) {
            validateText(username, "X-User-Name", 80);
            return bonus_.getPrivilege(username);
        }

        domain::UserInfo getUserInfo(const std::string& username) {
            return {listTickets(username), bonus_.getPrivilege(username).privilege};
        }

        std::vector<domain::TicketDetails> listTickets(const std::string& username) {
            validateText(username, "X-User-Name", 80);

            const auto tickets = tickets_.listTickets(username);
            if (tickets.empty()) return {};

            std::unordered_set<std::string> seen;
            std::vector<std::string> numbers;

            for (const auto& ticket : tickets) {
                if (seen.insert(ticket.flightNumber).second) {
                    numbers.push_back(ticket.flightNumber);
                }
            }

            std::unordered_map<std::string, domain::Flight> routes;

            for (const auto& flight : flights_.lookupFlights(numbers)) {
                routes.emplace(flight.flightNumber, flight);
            }

            std::vector<domain::TicketDetails> result;
            result.reserve(tickets.size());

            for (const auto& ticket : tickets) {
                const auto it = routes.find(ticket.flightNumber);
                if (it == routes.end()) {
                    throw InvalidResponse("Flight missing for ticket " + ticket.ticketUid);
                }

                result.push_back({ticket, it->second});
            }

            return result;
        }

        std::optional<domain::TicketDetails> getTicket(
            const std::string& username,
            const std::string& ticketUid
        ) {
            validateText(username, "X-User-Name", 80);

            const auto ticket = tickets_.getTicket(username, normalizeUid(ticketUid));
            if (!ticket) return std::nullopt;

            const auto flight = flights_.getFlight(ticket->flightNumber);
            if (!flight) {
                throw InvalidResponse("Flight missing for ticket " + ticketUid);
            }

            return domain::TicketDetails{*ticket, *flight};
        }

        domain::PurchaseResult buyTicket(
            const std::string& username,
            const Purchase& purchase
        ) {
            validateText(username, "X-User-Name", 80);
            validateText(purchase.flightNumber, "flightNumber", 20);

            if (purchase.price < 0) {
                throw ValidationError("price", "Must be non-negative");
            }

            const auto flight = flights_.getFlight(purchase.flightNumber);
            if (!flight) {
                throw ValidationError("flightNumber", "Flight not found");
            }
            if (flight->price != purchase.price) {
                throw ValidationError("price", "Price mismatch");
            }

            const auto uid = newTicketUid_();
            const auto payment = retryOnce([&] {
                return bonus_.applyBonus(username, uid, flight->price, purchase.paidFromBalance);
            });

            if (payment.paidByBonuses < 0 || payment.paidByBonuses > flight->price ||
                (!purchase.paidFromBalance && payment.paidByBonuses != 0)) {
                reverseBonus(username, uid);
                throw InvalidResponse("Invalid payment for " + uid);
            }

            const auto ticket = createTicket(username, uid, *flight);
            if (ticket.ticketUid != uid || ticket.flightNumber != flight->flightNumber ||
                ticket.price != flight->price || ticket.status != "PAID") {
                throw InvalidResponse("Unexpected ticket data for " + uid);
            }

            return {
                {ticket, *flight},
                flight->price - payment.paidByBonuses,
                payment.paidByBonuses,
                payment.privilege
            };
        }

        bool cancelTicket(const std::string& username, const std::string& ticketUid) {
            validateText(username, "X-User-Name", 80);
            const auto uid = normalizeUid(ticketUid);

            const bool canceled = retryOnce([&] {
                return tickets_.cancelTicket(username, uid);
            });

            if (!canceled) return false;

            reverseBonus(username, uid);
            return true;
        }

    private:
        FlightClient& flights_;
        TicketClient& tickets_;
        BonusClient& bonus_;
        std::function<std::string()> newTicketUid_;

        domain::Ticket createTicket(
            const std::string& username,
            const std::string& uid,
            const domain::Flight& flight
        ) {
            try {
                return retryOnce([&] {
                    return tickets_.putTicket(username, uid, flight.flightNumber, flight.price);
                });
            } catch (const TicketRejected&) {
                reverseBonus(username, uid);
                throw;
            } catch (const Unavailable&) {
                // Ответ мог потеряться уже после записи билета.
                const auto ticket = tickets_.getTicket(username, uid);
                if (ticket) return *ticket;
                throw Unavailable("Ticket creation not confirmed: " + uid);
            }
        }

        void reverseBonus(const std::string& username, const std::string& uid) {
            const bool reversed = retryOnce([&] {
                return bonus_.reverseBonus(username, uid);
            });

            if (!reversed) {
                throw InvalidResponse("Bonus operation missing for " + uid);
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
