module;

#include <stdexcept>
#include <string>

export module app.errors;

export namespace app {

    class ValidationError : public std::invalid_argument {
    public:
        ValidationError(const std::string& field, const std::string& message)
            : std::invalid_argument(message), field(field) {}

        std::string field;
    };

    class Unavailable : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    class InvalidResponse : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    class TicketRejected : public InvalidResponse {
    public:
        using InvalidResponse::InvalidResponse;
    };

}
