add_subdirectory(domain)
add_subdirectory(app)
add_subdirectory(adapters)
add_subdirectory(composition)

add_executable(flight_service main.cpp)

target_link_libraries(flight_service
    PRIVATE
        flight_composition
)

target_compile_features(flight_service PRIVATE cxx_std_20)
