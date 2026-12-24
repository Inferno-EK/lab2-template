if(POLICY CMP0153)
    cmake_policy(SET CMP0153 OLD)
endif()
find_package(Drogon CONFIG REQUIRED)
find_library(UUID_LIBRARY uuid REQUIRED)

add_library(gateway_http)

target_sources(gateway_http
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            drogon_server.cppm
            gateway_controller.cppm
            clients/service_clients.cppm
)

target_link_libraries(gateway_http
    PRIVATE
        Drogon::Drogon
        ${UUID_LIBRARY}
    PUBLIC
        gateway_app
)

target_compile_features(gateway_http PUBLIC cxx_std_20)
