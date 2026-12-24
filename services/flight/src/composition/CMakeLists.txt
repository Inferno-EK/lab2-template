add_library(flight_composition)

target_sources(flight_composition
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            application.cppm
)

target_link_libraries(flight_composition
    PUBLIC
        flight_app
        flight_http
        flight_postgres
)

target_compile_features(flight_composition PUBLIC cxx_std_20)
