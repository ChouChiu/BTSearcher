# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_search STATIC
    RelevanceScorer.h
    RelevanceScorer.cpp
    SearchOrchestrator.h
    SearchOrchestrator.cpp
    TorrentTableModel.h
    TorrentTableModel.cpp
    TorrentResultDelegate.h
    TorrentResultDelegate.cpp
    TorrentProxyModel.h
    TorrentProxyModel.cpp
    SubtitleGroupBuilder.h
    SubtitleGroupBuilder.cpp
    SubtitleGroupTreeModel.h
    SubtitleGroupTreeModel.cpp
    SearchBarWidget.h
    SearchBarWidget.cpp
    FilterSortBarWidget.h
    FilterSortBarWidget.cpp
    DetailPanelWidget.h
    DetailPanelWidget.cpp
    SearchWorkspaceWidget.h
    SearchWorkspaceWidget.cpp
)

target_include_directories(btsearcher_search
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_search
    PUBLIC
        btsearcher_shared
        btsearcher_ui
        btsearcher_metadata
        btsearcher_disclaimer
        btsearcher_library
        btsearcher::ela
        btsearcher::rapidfuzz
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_search PRIVATE -Wall -Wextra -Wpedantic)
endif()
