module;

#include <string>

export module domain.flight;

export namespace domain {

    struct Flight {
        std::string flightNumber;
        std::string fromAirport;
        std::string toAirport;
        std::string date;
        int price;
    };

}
