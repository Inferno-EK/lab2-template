if(POLICY CMP0153)
    cmake_policy(SET CMP0153 OLD)
endif()
find_package(Drogon CONFIG REQUIRED)

add_library(bonus_http)

target_sources(bonus_http
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            drogon_server.cppm
            bonus_controller.cppm
)

target_link_libraries(bonus_http
    PRIVATE
        Drogon::Drogon
    PUBLIC
        bonus_app
)

target_compile_features(bonus_http PUBLIC cxx_std_20)
