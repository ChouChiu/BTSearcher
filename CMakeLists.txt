# SPDX-License-Identifier: AGPL-3.0-or-later

cmake_minimum_required(VERSION 3.21)
project(BTSearcher VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_TESTING "Build automated tests" ON)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CodeQuality.cmake")

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    Sql
    Concurrent
    Xml
    WebEngineWidgets
    LinguistTools
    Test
)
find_package(Qt6Keychain REQUIRED)
find_package(pugixml REQUIRED)

find_package(unofficial-gumbo CONFIG QUIET)
add_library(btsearcher_gumbo INTERFACE)
add_library(btsearcher::gumbo ALIAS btsearcher_gumbo)
if(TARGET unofficial::gumbo::gumbo)
    target_link_libraries(btsearcher_gumbo INTERFACE unofficial::gumbo::gumbo)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GUMBO REQUIRED IMPORTED_TARGET gumbo)
    target_link_libraries(btsearcher_gumbo INTERFACE PkgConfig::GUMBO)
endif()

if(BUILD_TESTING)
    enable_testing()
    find_package(GTest REQUIRED)
endif()

add_subdirectory(src/shared)

set(BTSEARCHER_OPTIONAL_SUBDIRS
    src/features/metadata
    src/features/disclaimer
    src/features/library
    src/features/auth
    src/features/providers
    src/features/settings
    src/features/search
    src/app
)

foreach(_subdir IN LISTS BTSEARCHER_OPTIONAL_SUBDIRS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_subdir}/CMakeLists.txt")
        add_subdirectory("${_subdir}")
    endif()
endforeach()

if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
endif()
