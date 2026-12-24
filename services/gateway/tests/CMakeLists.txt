find_package(GTest CONFIG REQUIRED)

add_executable(gateway_service_tests
    app/gateway_service_test.cpp
)

target_link_libraries(gateway_service_tests
    PRIVATE
        GTest::gtest_main
        gateway_app
)

target_compile_features(gateway_service_tests PRIVATE cxx_std_20)

include(GoogleTest)
gtest_discover_tests(gateway_service_tests)
