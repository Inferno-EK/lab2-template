add_library(gateway_composition)

target_sources(gateway_composition
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            application.cppm
)

target_link_libraries(gateway_composition
    PUBLIC
        gateway_app
        gateway_http
)

target_compile_features(gateway_composition PUBLIC cxx_std_20)
