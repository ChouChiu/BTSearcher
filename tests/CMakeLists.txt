# SPDX-License-Identifier: AGPL-3.0-or-later

set(BTSEARCHER_TEST_FIXTURES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

function(btsearcher_add_gtest target_name source_file)
    add_executable(${target_name} "${source_file}")
    target_include_directories(${target_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${target_name} PRIVATE
        TEST_FIXTURES_DIR="${BTSEARCHER_TEST_FIXTURES_DIR}"
    )
    target_link_libraries(${target_name} PRIVATE
        ${ARGN}
        GTest::gtest
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME ${target_name} COMMAND ${target_name})
endfunction()

btsearcher_add_gtest(test_shared
    shared/test_shared.cpp
    btsearcher_shared
)

btsearcher_add_gtest(test_metadata
    metadata/test_metadata.cpp
    btsearcher_metadata
)

btsearcher_add_gtest(test_providers
    providers/test_providers.cpp
    btsearcher_providers
    btsearcher_auth
)

btsearcher_add_gtest(test_torrent_proxy_model
    search/test_torrent_proxy_model.cpp
    btsearcher_search
)

btsearcher_add_gtest(test_library_and_disclaimer
    library/test_library_and_disclaimer.cpp
    btsearcher_library
    btsearcher_disclaimer
    btsearcher_settings
)

add_executable(test_gui_smoke
    ui/test_gui_smoke.cpp
)
target_include_directories(test_gui_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(test_gui_smoke PRIVATE
    TEST_FIXTURES_DIR="${BTSEARCHER_TEST_FIXTURES_DIR}"
)
target_link_libraries(test_gui_smoke PRIVATE
    btsearcher_app
    Qt6::Test
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_gui_smoke PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME test_gui_smoke COMMAND test_gui_smoke)
set_tests_properties(test_gui_smoke PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
