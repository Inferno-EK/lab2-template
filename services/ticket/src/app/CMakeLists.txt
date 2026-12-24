add_library(ticket_app)

target_sources(ticket_app
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            ticket_repository.cppm
            ticket_service.cppm
)

target_link_libraries(ticket_app PUBLIC ticket_domain)
target_compile_features(ticket_app PUBLIC cxx_std_20)
