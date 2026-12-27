# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_metadata STATIC
    MetadataIdParser.h
    MetadataIdParser.cpp
    MetadataCache.h
    MetadataCache.cpp
    MetadataJsonParsers.h
    MetadataJsonParsers.cpp
    ReleaseMetadataParser.h
    ReleaseMetadataParser.cpp
    internal/SizeParser.h
    internal/SizeParser.cpp
    internal/QualityParser.h
    internal/QualityParser.cpp
    internal/VersionParser.h
    internal/VersionParser.cpp
    internal/EpisodeGroupParser.h
    internal/EpisodeGroupParser.cpp
    MetadataResolver.h
    MetadataResolver.cpp
)

target_include_directories(btsearcher_metadata
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_metadata
    PUBLIC
        btsearcher_shared
        Qt6::Core
        Qt6::Network
        Qt6::Sql
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_metadata PRIVATE -Wall -Wextra -Wpedantic)
endif()
