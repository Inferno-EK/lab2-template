add_library(flight_app)

target_sources(flight_app
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            flight_repository.cppm
            flight_service.cppm
)

target_link_libraries(flight_app PUBLIC flight_domain)
target_compile_features(flight_app PUBLIC cxx_std_20)
