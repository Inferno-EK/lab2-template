add_subdirectory(domain)
add_subdirectory(app)
add_subdirectory(adapters)
add_subdirectory(composition)

add_executable(bonus_service main.cpp)

target_link_libraries(bonus_service
    PRIVATE
        bonus_composition
)

target_compile_features(bonus_service PRIVATE cxx_std_20)
