add_subdirectory(domain)
add_subdirectory(app)
add_subdirectory(adapters)
add_subdirectory(composition)

add_executable(ticket_service main.cpp)

target_link_libraries(ticket_service
    PRIVATE
        ticket_composition
)

target_compile_features(ticket_service PRIVATE cxx_std_20)
