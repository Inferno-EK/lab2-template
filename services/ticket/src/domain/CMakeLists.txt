add_library(ticket_domain)

target_sources(ticket_domain
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            ticket.cppm
)

target_compile_features(ticket_domain PUBLIC cxx_std_20)
