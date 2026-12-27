# SPDX-License-Identifier: AGPL-3.0-or-later

include(FetchContent)

set(_btsearcher_saved_clang_tidy "${CMAKE_CXX_CLANG_TIDY}")
set(CMAKE_CXX_CLANG_TIDY "")

find_package(lexbor CONFIG QUIET)
add_library(btsearcher_lexbor INTERFACE)
add_library(btsearcher::lexbor ALIAS btsearcher_lexbor)
if(TARGET lexbor::lexbor_static)
    target_link_libraries(btsearcher_lexbor INTERFACE lexbor::lexbor_static)
elseif(TARGET lexbor::lexbor)
    target_link_libraries(btsearcher_lexbor INTERFACE lexbor::lexbor)
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LEXBOR QUIET IMPORTED_TARGET lexbor)
    endif()
    if(TARGET PkgConfig::LEXBOR)
        target_link_libraries(btsearcher_lexbor INTERFACE PkgConfig::LEXBOR)
    else()
        set(LEXBOR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
        set(LEXBOR_BUILD_STATIC ON CACHE BOOL "" FORCE)
        set(LEXBOR_BUILD_SEPARATELY OFF CACHE BOOL "" FORCE)
        set(LEXBOR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(LEXBOR_BUILD_TESTS_CPP OFF CACHE BOOL "" FORCE)
        set(LEXBOR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(LEXBOR_INSTALL_HEADERS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            lexbor
            GIT_REPOSITORY https://github.com/lexbor/lexbor.git
            GIT_TAG v3.0.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(lexbor)
        if(TARGET lexbor_static)
            set_target_properties(lexbor_static PROPERTIES POSITION_INDEPENDENT_CODE ON)
            get_target_property(_lxb_inc lexbor_static INTERFACE_INCLUDE_DIRECTORIES)
            if(_lxb_inc)
                target_include_directories(btsearcher_lexbor SYSTEM INTERFACE ${_lxb_inc})
            endif()
            target_link_libraries(btsearcher_lexbor INTERFACE lexbor_static)
        else()
            target_link_libraries(btsearcher_lexbor INTERFACE lexbor)
        endif()
    endif()
endif()

find_package(rapidfuzz CONFIG QUIET)
add_library(btsearcher_rapidfuzz INTERFACE)
add_library(btsearcher::rapidfuzz ALIAS btsearcher_rapidfuzz)
if(TARGET rapidfuzz::rapidfuzz)
    target_link_libraries(btsearcher_rapidfuzz INTERFACE rapidfuzz::rapidfuzz)
else()
    set(RAPIDFUZZ_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        rapidfuzz
        GIT_REPOSITORY https://github.com/rapidfuzz/rapidfuzz-cpp.git
        GIT_TAG v4.1.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(rapidfuzz)
    target_include_directories(btsearcher_rapidfuzz SYSTEM INTERFACE "${rapidfuzz_SOURCE_DIR}")
endif()

find_package(ElaWidgetTools CONFIG QUIET)
add_library(btsearcher_ela INTERFACE)
add_library(btsearcher::ela ALIAS btsearcher_ela)
if(TARGET Ela::WidgetTools)
    target_link_libraries(btsearcher_ela INTERFACE Ela::WidgetTools)
else()
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    if(NOT TARGET Qt6::WidgetsPrivate)
        find_package(Qt6 REQUIRED COMPONENTS WidgetsPrivate)
    endif()
    set(QT_VERSION_MAJOR 6)
    set(ELAWIDGETTOOLS_BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        elawidgettools
        URL https://github.com/Liniyous/ElaWidgetTools/archive/d4893194681999b76f03769ff5e49ffd8d17469c.tar.gz
        SOURCE_SUBDIR ElaWidgetTools
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        PATCH_COMMAND "${CMAKE_COMMAND}" "-DELA_SRC_DIR=<SOURCE_DIR>" -P "${CMAKE_SOURCE_DIR}/cmake/PatchElaWidgetTools.cmake"
    )
    FetchContent_MakeAvailable(elawidgettools)
    if(TARGET ElaWidgetTools)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(ElaWidgetTools PRIVATE -w)
        endif()
        set_target_properties(ElaWidgetTools PROPERTIES POSITION_INDEPENDENT_CODE ON)
        target_include_directories(btsearcher_ela SYSTEM INTERFACE
            "${elawidgettools_SOURCE_DIR}/ElaWidgetTools"
            "${elawidgettools_SOURCE_DIR}/ElaWidgetTools/private"
            "${elawidgettools_SOURCE_DIR}/ElaWidgetTools/Development"
            "${elawidgettools_SOURCE_DIR}/ElaWidgetTools/Development/Command"
        )
        target_link_libraries(btsearcher_ela INTERFACE ElaWidgetTools)
    endif()
endif()

set(CMAKE_CXX_CLANG_TIDY "${_btsearcher_saved_clang_tidy}")
