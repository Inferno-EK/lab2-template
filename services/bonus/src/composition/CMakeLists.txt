add_library(bonus_composition)

target_sources(bonus_composition
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            application.cppm
)

target_link_libraries(bonus_composition
    PUBLIC
        bonus_app
        bonus_http
        bonus_postgres
)

target_compile_features(bonus_composition PUBLIC cxx_std_20)
