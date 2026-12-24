find_package(PostgreSQL REQUIRED)

add_library(bonus_postgres)

target_sources(bonus_postgres
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            postgres_repository.cppm
)

target_link_libraries(bonus_postgres
    PUBLIC
        bonus_app
    PRIVATE
        PostgreSQL::PostgreSQL
)

target_compile_features(bonus_postgres PUBLIC cxx_std_20)
