find_package(GTest CONFIG REQUIRED)

add_executable(flight_service_tests
    app/flight_service_test.cpp
)

target_link_libraries(flight_service_tests
    PRIVATE
        GTest::gtest_main
        flight_app
)

target_compile_features(flight_service_tests PRIVATE cxx_std_20)

include(GoogleTest)
gtest_discover_tests(flight_service_tests)
