# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_library STATIC
    LibraryRepository.h
    LibraryRepository.cpp
    FavoritesWidget.h
    FavoritesWidget.cpp
    HistoryWidget.h
    HistoryWidget.cpp
)

target_link_libraries(btsearcher_library
    PUBLIC
        btsearcher_shared
        btsearcher_ui
        btsearcher::ela
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Sql
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_library PRIVATE -Wall -Wextra -Wpedantic)
endif()
