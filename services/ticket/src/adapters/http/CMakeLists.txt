if(POLICY CMP0153)
    cmake_policy(SET CMP0153 OLD)
endif()
find_package(Drogon CONFIG REQUIRED)

add_library(ticket_http)

target_sources(ticket_http
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            drogon_server.cppm
            ticket_controller.cppm
)

target_link_libraries(ticket_http
    PRIVATE
        Drogon::Drogon
    PUBLIC
        ticket_app
)

target_compile_features(ticket_http PUBLIC cxx_std_20)
