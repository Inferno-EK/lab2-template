add_library(ticket_composition)

target_sources(ticket_composition
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            application.cppm
)

target_link_libraries(ticket_composition
    PUBLIC
        ticket_app
        ticket_http
        ticket_postgres
)

target_compile_features(ticket_composition PUBLIC cxx_std_20)
