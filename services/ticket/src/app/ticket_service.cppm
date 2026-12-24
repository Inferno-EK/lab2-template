module;

#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module app.ticket_service;

import domain.ticket;
import app.ticket_repository;

export namespace app {

    struct TicketCreate {
        std::string flightNumber;
        int price;
    };

    struct PutTicketResult {
        domain::Ticket ticket;
        bool created;
    };

    class ValidationError : public std::invalid_argument {
    public:
        ValidationError(const std::string& field, const std::string& message)
            : std::invalid_argument(message), field(field) {}

        std::string field;
    };

    class TicketConflict : public std::logic_error {
    public:
        TicketConflict() : std::logic_error("Ticket UID already in use") {}
    };

    class TicketService {
    public:
        explicit TicketService(TicketRepository& repository)
            : repository_(repository) {}

        std::vector<domain::Ticket> listTickets(const std::string& username) {
            validateText(username, "X-User-Name", 80);
            return repository_.findByUser(username);
        }

        std::optional<domain::Ticket> getTicket(
            const std::string& username,
            const std::string& ticketUid
        ) {
            validateText(username, "X-User-Name", 80);
            return repository_.findByUid(username, normalizeUid(ticketUid));
        }

        PutTicketResult putTicket(
            const std::string& username,
            const std::string& ticketUid,
            TicketCreate data
        ) {
            validateText(username, "X-User-Name", 80);
            validateText(data.flightNumber, "flightNumber", 20);

            if (data.price < 0) {
                throw ValidationError("price", "Must be non-negative");
            }

            domain::Ticket ticket{
                normalizeUid(ticketUid),
                username,
                std::move(data.flightNumber),
                data.price,
                domain::TicketStatus::Paid
            };

            if (repository_.tryCreate(ticket)) {
                return {std::move(ticket), true};
            }

            auto existing = repository_.findByUid(username, ticket.ticketUid);

            if (!existing || existing->flightNumber != ticket.flightNumber ||
                existing->price != ticket.price) {
                throw TicketConflict();
            }

            return {std::move(*existing), false};
        }

        bool cancelTicket(
            const std::string& username,
            const std::string& ticketUid
        ) {
            validateText(username, "X-User-Name", 80);
            return repository_.cancel(username, normalizeUid(ticketUid));
        }

        void checkHealth() {
            repository_.checkHealth();
        }

    private:
        TicketRepository& repository_;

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
