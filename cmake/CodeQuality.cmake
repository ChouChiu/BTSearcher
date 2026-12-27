# SPDX-License-Identifier: AGPL-3.0-or-later

option(BTSEARCHER_ENABLE_CCACHE "Enable ccache compiler launcher if available" ON)
option(BTSEARCHER_ENABLE_CLANG_TIDY "Enable clang-tidy during build" OFF)

if(BTSEARCHER_ENABLE_CCACHE)
    find_program(BTSEARCHER_CCACHE_PROGRAM ccache)
    if(BTSEARCHER_CCACHE_PROGRAM)
        if(NOT CMAKE_CXX_COMPILER_LAUNCHER)
            set(CMAKE_CXX_COMPILER_LAUNCHER "${BTSEARCHER_CCACHE_PROGRAM}")
            message(STATUS "BTSearcher: ccache enabled (${BTSEARCHER_CCACHE_PROGRAM})")
        endif()
    else()
        message(STATUS "BTSearcher: ccache requested but not found; continuing without ccache")
    endif()
endif()

find_program(BTSEARCHER_CLANG_TIDY_PROGRAM clang-tidy)
set(BTSEARCHER_CLANG_TIDY_EXTRA_ARGS)
if(BTSEARCHER_CLANG_TIDY_PROGRAM)
    execute_process(
        COMMAND "${BTSEARCHER_CLANG_TIDY_PROGRAM}" --help
        OUTPUT_VARIABLE _btsearcher_clang_tidy_help
        ERROR_QUIET
    )
    if(_btsearcher_clang_tidy_help MATCHES "--removed-arg")
        list(APPEND BTSEARCHER_CLANG_TIDY_EXTRA_ARGS "--removed-arg=-mno-direct-extern-access")
    endif()
endif()

if(BTSEARCHER_ENABLE_CLANG_TIDY)
    if(BTSEARCHER_CLANG_TIDY_PROGRAM)
        set(CMAKE_CXX_CLANG_TIDY
            "${BTSEARCHER_CLANG_TIDY_PROGRAM}"
            "--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy"
            ${BTSEARCHER_CLANG_TIDY_EXTRA_ARGS}
        )
        message(STATUS "BTSearcher: clang-tidy enabled during build (${BTSEARCHER_CLANG_TIDY_PROGRAM})")
    else()
        message(WARNING "BTSearcher: BTSEARCHER_ENABLE_CLANG_TIDY=ON but clang-tidy was not found")
    endif()
endif()

find_program(BTSEARCHER_CLANG_FORMAT_PROGRAM clang-format)
if(BTSEARCHER_CLANG_FORMAT_PROGRAM)
    file(GLOB_RECURSE BTSEARCHER_FORMAT_FILES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/*.h"
        "${CMAKE_SOURCE_DIR}/src/*.cpp"
        "${CMAKE_SOURCE_DIR}/tests/*.h"
        "${CMAKE_SOURCE_DIR}/tests/*.cpp"
    )

    add_custom_target(format
        COMMAND "${BTSEARCHER_CLANG_FORMAT_PROGRAM}" -i ${BTSEARCHER_FORMAT_FILES}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Formatting C++ sources with clang-format"
        VERBATIM
    )

    add_custom_target(format-check
        COMMAND "${BTSEARCHER_CLANG_FORMAT_PROGRAM}" --dry-run --Werror ${BTSEARCHER_FORMAT_FILES}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Checking C++ formatting with clang-format"
        VERBATIM
    )
endif()

find_program(BTSEARCHER_RUN_CLANG_TIDY_PROGRAM run-clang-tidy)
if(BTSEARCHER_CLANG_TIDY_PROGRAM)
    if(BTSEARCHER_RUN_CLANG_TIDY_PROGRAM)
        execute_process(
            COMMAND "${BTSEARCHER_RUN_CLANG_TIDY_PROGRAM}" --help
            OUTPUT_VARIABLE _btsearcher_run_tidy_help
            ERROR_QUIET
        )
        set(_btsearcher_run_tidy_extra_args)
        if(_btsearcher_run_tidy_help MATCHES "-removed-arg")
            list(APPEND _btsearcher_run_tidy_extra_args "-removed-arg=-mno-direct-extern-access")
        endif()

        add_custom_target(lint
            COMMAND "${BTSEARCHER_RUN_CLANG_TIDY_PROGRAM}"
                -clang-tidy-binary "${BTSEARCHER_CLANG_TIDY_PROGRAM}"
                -p "${CMAKE_BINARY_DIR}"
                -warnings-as-errors=*
                -quiet
                ${_btsearcher_run_tidy_extra_args}
                "^${CMAKE_SOURCE_DIR}/src/.*\\.cpp$"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            COMMENT "Running parallel clang-tidy across src/"
            USES_TERMINAL
            VERBATIM
        )
    else()
        file(GLOB_RECURSE BTSEARCHER_LINT_FILES CONFIGURE_DEPENDS
            "${CMAKE_SOURCE_DIR}/src/*.cpp"
        )
        list(FILTER BTSEARCHER_LINT_FILES EXCLUDE REGEX "(_autogen/|/qrc_[^/]+\\.cpp$)")

        add_custom_target(lint
            COMMAND "${BTSEARCHER_CLANG_TIDY_PROGRAM}"
                -p "${CMAKE_BINARY_DIR}"
                "--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy"
                "--warnings-as-errors=*"
                "--quiet"
                ${BTSEARCHER_CLANG_TIDY_EXTRA_ARGS}
                ${BTSEARCHER_LINT_FILES}
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            COMMENT "Running clang-tidy across src/"
            USES_TERMINAL
            VERBATIM
        )
    endif()
endif()
