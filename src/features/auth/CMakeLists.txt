# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(btsearcher_auth STATIC
    CaptchaDialog.h
    CaptchaDialog.cpp
    WebLoginDialog.h
    WebLoginDialog.cpp
    AuthService.h
    AuthService.cpp
)

target_include_directories(btsearcher_auth
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_auth
    PUBLIC
        btsearcher_shared
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::WebEngineWidgets
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_auth PRIVATE -Wall -Wextra -Wpedantic)
endif()
