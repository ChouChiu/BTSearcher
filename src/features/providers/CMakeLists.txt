# SPDX-License-Identifier: AGPL-3.0-or-later

include(core_sources.cmake)
include(ext_sources.cmake)

add_library(btsearcher_providers STATIC
    ISiteProvider.h
    ProviderRegistry.h
    ProviderRegistry.cpp
    ${BTSEARCHER_PROVIDERS_CORE_SOURCES}
    ${BTSEARCHER_PROVIDERS_EXT_SOURCES}
)

target_include_directories(btsearcher_providers
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_providers
    PUBLIC
        btsearcher_shared
        btsearcher_metadata
        pugixml::pugixml
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_providers PRIVATE -Wall -Wextra -Wpedantic)
endif()
