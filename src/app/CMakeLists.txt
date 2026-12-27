# SPDX-License-Identifier: AGPL-3.0-or-later

set(_i18n_out_dir "${CMAKE_CURRENT_BINARY_DIR}/i18n")
file(MAKE_DIRECTORY "${_i18n_out_dir}")

set(_ts_zh "${CMAKE_SOURCE_DIR}/translations/btsearcher_zh_CN.ts")
set(_ts_en "${CMAKE_SOURCE_DIR}/translations/btsearcher_en_US.ts")
set(_qm_zh "${_i18n_out_dir}/btsearcher_zh_CN.qm")
set(_qm_en "${_i18n_out_dir}/btsearcher_en_US.qm")

add_custom_command(
    OUTPUT "${_qm_zh}"
    COMMAND Qt6::lrelease -silent "${_ts_zh}" -qm "${_qm_zh}"
    DEPENDS "${_ts_zh}"
    COMMENT "Compiling zh_CN translation"
    VERBATIM
)

add_custom_command(
    OUTPUT "${_qm_en}"
    COMMAND Qt6::lrelease -silent "${_ts_en}" -qm "${_qm_en}"
    DEPENDS "${_ts_en}"
    COMMENT "Compiling en_US translation"
    VERBATIM
)

set(_generated_qrc "${CMAKE_CURRENT_BINARY_DIR}/btsearcher_app_assets.qrc")
file(WRITE "${_generated_qrc}"
"<!DOCTYPE RCC>\n"
"<RCC version=\"1.0\">\n"
"    <qresource prefix=\"/i18n\">\n"
"        <file alias=\"btsearcher_zh_CN.qm\">${_qm_zh}</file>\n"
"        <file alias=\"btsearcher_en_US.qm\">${_qm_en}</file>\n"
"    </qresource>\n"
"    <qresource prefix=\"/legal\">\n"
"        <file alias=\"LICENSE\">${CMAKE_SOURCE_DIR}/LICENSE</file>\n"
"    </qresource>\n"
"</RCC>\n"
)

set(_generated_qrc_cpp "${CMAKE_CURRENT_BINARY_DIR}/qrc_btsearcher_app_assets.cpp")
add_custom_command(
    OUTPUT "${_generated_qrc_cpp}"
    COMMAND Qt6::rcc --name btsearcher_app_assets -o "${_generated_qrc_cpp}" "${_generated_qrc}"
    DEPENDS "${_qm_zh}" "${_qm_en}" "${CMAKE_SOURCE_DIR}/LICENSE" "${_generated_qrc}"
    COMMENT "Generating embedded translation and license resources"
    VERBATIM
)

add_library(btsearcher_app STATIC
    AccessibilityHelper.h
    AccessibilityHelper.cpp
    ThemeManager.h
    ThemeManager.cpp
    AboutDialog.h
    AboutDialog.cpp
    AppContext.h
    AppContext.cpp
    UiStateStore.h
    UiStateStore.cpp
    SiteStatusDialog.h
    SiteStatusDialog.cpp
    ShortcutsDialog.h
    ShortcutsDialog.cpp
    TorrentActionController.h
    TorrentActionController.cpp
    MainWindow.h
    MainWindow.cpp
    "${CMAKE_SOURCE_DIR}/resources/resources.qrc"
    "${_generated_qrc_cpp}"
)

target_include_directories(btsearcher_app
    PUBLIC
        "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(btsearcher_app
    PUBLIC
        btsearcher_shared
        btsearcher_ui
        btsearcher_metadata
        btsearcher_disclaimer
        btsearcher_library
        btsearcher_providers
        btsearcher_settings
        btsearcher_search
        btsearcher::ela
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::Sql
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher_app PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(btsearcher
    "${CMAKE_SOURCE_DIR}/src/main.cpp"
)

target_link_libraries(btsearcher
    PRIVATE
        btsearcher_app
)

set_target_properties(btsearcher PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(btsearcher PRIVATE -Wall -Wextra -Wpedantic)
endif()
