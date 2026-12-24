add_library(bonus_domain)

target_sources(bonus_domain
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            bonus.cppm
)

target_compile_features(bonus_domain PUBLIC cxx_std_20)
