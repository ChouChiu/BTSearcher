# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_settings STATIC
    SettingsService.h
    SettingsService.cpp
    SitesSettingsTab.h
    SitesSettingsTab.cpp
    MetadataSettingsTab.h
    MetadataSettingsTab.cpp
    NetworkSettingsTab.h
    NetworkSettingsTab.cpp
    GeneralSettingsTab.h
    GeneralSettingsTab.cpp
    SettingsDialog.h
    SettingsDialog.cpp
)

target_include_directories(btsearcher_settings
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_settings
    PUBLIC
        btsearcher_shared
        btsearcher_ui
        btsearcher_providers
        btsearcher::ela
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_settings PRIVATE -Wall -Wextra -Wpedantic)
endif()
