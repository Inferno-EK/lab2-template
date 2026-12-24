add_library(gateway_domain)

target_sources(gateway_domain
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            gateway.cppm
)

target_compile_features(gateway_domain PUBLIC cxx_std_20)
