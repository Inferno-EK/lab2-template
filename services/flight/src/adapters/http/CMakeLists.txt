if(POLICY CMP0153)
    cmake_policy(SET CMP0153 OLD)
endif()
find_package(Drogon CONFIG REQUIRED)

add_library(flight_http)

target_sources(flight_http
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            drogon_server.cppm
            flight_controller.cppm
)

target_link_libraries(flight_http
    PRIVATE
        Drogon::Drogon
    PUBLIC
        flight_app
)

target_compile_features(flight_http PUBLIC cxx_std_20)
