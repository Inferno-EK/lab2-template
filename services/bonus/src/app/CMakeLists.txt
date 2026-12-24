add_library(bonus_app)

target_sources(bonus_app
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            bonus_repository.cppm
            bonus_service.cppm
)

target_link_libraries(bonus_app PUBLIC bonus_domain)
target_compile_features(bonus_app PUBLIC cxx_std_20)
