find_package(PostgreSQL REQUIRED)

add_library(ticket_postgres)

target_sources(ticket_postgres
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            postgres_repository.cppm
)

target_link_libraries(ticket_postgres
    PUBLIC
        ticket_app
    PRIVATE
        PostgreSQL::PostgreSQL
)

target_compile_features(ticket_postgres PUBLIC cxx_std_20)
