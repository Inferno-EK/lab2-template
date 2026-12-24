find_package(GTest CONFIG REQUIRED)

add_executable(bonus_service_tests
    app/bonus_service_test.cpp
)

target_link_libraries(bonus_service_tests
    PRIVATE
        GTest::gtest_main
        bonus_app
)

target_compile_features(bonus_service_tests PRIVATE cxx_std_20)

include(GoogleTest)
gtest_discover_tests(bonus_service_tests)
