add_library(flight_domain)

target_sources(flight_domain
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            flight.cppm
)

target_compile_features(flight_domain PUBLIC cxx_std_20)
