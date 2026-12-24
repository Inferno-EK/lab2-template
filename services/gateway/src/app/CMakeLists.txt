add_library(gateway_app)

target_sources(gateway_app
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            flight_client.cppm
            ticket_client.cppm
            bonus_client.cppm
            errors.cppm
            gateway_service.cppm
)

target_link_libraries(gateway_app PUBLIC gateway_domain)
target_compile_features(gateway_app PUBLIC cxx_std_20)
