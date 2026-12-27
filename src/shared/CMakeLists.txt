# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_shared STATIC
    domain/Category.h
    domain/Category.cpp
    domain/MetadataInfo.h
    domain/TorrentResult.h
    domain/TorrentResult.cpp
    domain/SearchQuery.h
    domain/SiteConfig.h
    logging/Logger.h
    logging/Logger.cpp
    net/SiteCookieJar.h
    net/SiteCookieJar.cpp
    net/HttpClient.h
    net/HttpClient.cpp
    net/HtmlDocument.h
    net/HtmlDocument.cpp
    security/CredentialStore.h
    security/CredentialStore.cpp
    storage/SqlHelpers.h
    storage/AppDatabase.h
    storage/AppDatabase.cpp
)

target_include_directories(btsearcher_shared
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_shared
    PUBLIC
        Qt6::Core
        Qt6::Network
        Qt6::Sql
        Qt6Keychain::Qt6Keychain
        btsearcher::lexbor
        btsearcher::re2
        spdlog::spdlog
        nlohmann_json::nlohmann_json
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_shared PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(btsearcher_ui STATIC
    ui/FluentUiHelpers.h
    ui/FluentUiHelpers.cpp
)

target_include_directories(btsearcher_ui
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_ui
    PUBLIC
        btsearcher::ela
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_ui PRIVATE -Wall -Wextra -Wpedantic)
endif()
