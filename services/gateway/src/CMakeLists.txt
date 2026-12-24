add_subdirectory(domain)
add_subdirectory(app)
add_subdirectory(adapters)
add_subdirectory(composition)

add_executable(gateway_service main.cpp)

target_link_libraries(gateway_service
    PRIVATE
        gateway_composition
)

target_compile_features(gateway_service PRIVATE cxx_std_20)
