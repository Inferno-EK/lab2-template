find_package(GTest CONFIG REQUIRED)

add_executable(ticket_service_tests
    app/ticket_service_test.cpp
)

target_link_libraries(ticket_service_tests
    PRIVATE
        GTest::gtest_main
        ticket_app
)

target_compile_features(ticket_service_tests PRIVATE cxx_std_20)

include(GoogleTest)
gtest_discover_tests(ticket_service_tests)
