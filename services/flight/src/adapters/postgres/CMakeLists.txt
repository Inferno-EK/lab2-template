find_package(PostgreSQL REQUIRED)

add_library(flight_postgres)

target_sources(flight_postgres
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            postgres_repository.cppm
)

target_link_libraries(flight_postgres
    PUBLIC
        flight_app
    PRIVATE
        PostgreSQL::PostgreSQL
)

target_compile_features(flight_postgres PUBLIC cxx_std_20)
