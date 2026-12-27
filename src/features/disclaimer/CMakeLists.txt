# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_disclaimer STATIC
    DisclaimerService.h
    DisclaimerService.cpp
    DisclaimerDialog.h
    DisclaimerDialog.cpp
    DisclaimerBanner.h
    DisclaimerBanner.cpp
)

target_link_libraries(btsearcher_disclaimer
    PUBLIC
        btsearcher_shared
        btsearcher::ela
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Sql
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_disclaimer PRIVATE -Wall -Wextra -Wpedantic)
endif()
