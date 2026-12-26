cmake_minimum_required(VERSION 3.0.0) 

# project setting: name ver dir fmt
project(eco_test_unit VERSION ${VERSION})
set(PRJ_FMT "exe")
set(PRJ_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
set(PRJ_VER ${PRJ_DIR}/test/unit/version.h)
set(CPP_VER 17)

# src files: the tests of number and cast, they only depend on the headers.
# ref_d2d.c/ref_f2d.c are the wrappers of upstream ryu.
set(CAST_TEST_FILES
    ${PRJ_DIR}/test/unit/test_number.cpp
    ${PRJ_DIR}/test/unit/cast/test_cast_def.cpp
    ${PRJ_DIR}/test/unit/cast/test_integer_to_string.cpp
    ${PRJ_DIR}/test/unit/cast/test_string_to_integer.cpp
    ${PRJ_DIR}/test/unit/cast/test_ryu_migration.cpp
    ${PRJ_DIR}/test/unit/cast/test_zmij_migration.cpp
    ${PRJ_DIR}/test/unit/cast/test_double_to_string.cpp
    ${PRJ_DIR}/test/unit/cast/test_string_to_double.cpp
    ${PRJ_DIR}/test/3rd/ryu/ref_d2d.c
    ${PRJ_DIR}/test/3rd/ryu/ref_f2d.c
    ${PRJ_DIR}/test/3rd/zmij/zmij.cc)

# src files: the tests of xml and yml, they only depend on the headers.
set(MARKUP_TEST_FILES
    ${PRJ_DIR}/test/unit/markup/test_xml.cpp
    ${PRJ_DIR}/test/unit/markup/test_yml.cpp)
set_source_files_properties(${MARKUP_TEST_FILES} PROPERTIES
    COMPILE_DEFINITIONS ECO_TEST_CONFIG_DIR="${PRJ_DIR}/bin/eco/config")

# src files: format and printf.
set(FORMAT_TEST_FILES
    ${PRJ_DIR}/test/unit/format/test_string_input.cpp
    ${PRJ_DIR}/test/unit/format/test_format.cpp
    ${PRJ_DIR}/test/unit/format/test_printf.cpp
    ${PRJ_DIR}/test/unit/format/test_fmt_migration.cpp
    ${PRJ_DIR}/test/3rd/fmt/src/format.cc)

# third-party libraries of the tests.
set(TEST_3RD_DIRS
    ${PRJ_DIR}/test/3rd
    ${PRJ_DIR}/test/3rd/ryu
    ${PRJ_DIR}/test/3rd/fmt/include)

# src files
set(SRC_FILES
    ${CAST_TEST_FILES}
    ${FORMAT_TEST_FILES}
    ${MARKUP_TEST_FILES}
    ${PRJ_DIR}/src/log/config.cpp
    ${PRJ_DIR}/src/log/log.cpp
    ${PRJ_DIR}/src/except.cpp
    ${PRJ_DIR}/test/unit/test_elog.cpp
    ${PRJ_DIR}/src/thread.cpp
    ${PRJ_DIR}/src/rtt.cpp
    #${PRJ_DIR}/src/plugin.cpp
    #${PRJ_DIR}/test/unit/plugin/plugin_logger.cpp
    #${PRJ_DIR}/test/unit/plugin/test_plugin.cpp
    ${PRJ_DIR}/test/unit/lockfree/test_queue.cpp
    ${PRJ_DIR}/test/unit/sync/test_spinlock.cpp
    ${PRJ_DIR}/test/unit/test_except.cpp
    ${PRJ_DIR}/test/unit/lockfree/test_freepool.cpp
    ${PRJ_DIR}/test/unit/lockfree/test_spanpool.cpp
    ${PRJ_DIR}/test/unit/lockfree/test_freelist.cpp)

# include lib & dir: target private
find_package(GTest)
set(INC_DIRS
    ${PRJ_DIR}/test/unit
    ${TEST_3RD_DIRS})
set(LINK_LIBS GTest::gtest GTest::gtest_main)

# The cast tests compare millions of random numbers. Debug builds compile them
# with -O2; Release builds keep the project-wide optimization flags.
if(CMAKE_BUILD_TYPE STREQUAL "Debug"
        OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang"
            AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        set_source_files_properties(${CAST_TEST_FILES} ${FORMAT_TEST_FILES}
            PROPERTIES COMPILE_FLAGS "-O2")
    endif()
endif()

# apply with cpp11
include(${PRJ_DIR}/inc/eco/pak/cmake/c++.cmake)

# Dedicated test binary of number and cast. The main eco_test_unit target
# currently has unrelated missing log/except/os symbols in this tree; this
# target keeps the cast tests runnable on its own:
#   eco_test_cast                                   correctness
#   eco_test_cast --gtest_also_run_disabled_tests --gtest_filter=*exhaustive*
#   ECO_TEST_SCALE=10 eco_test_cast                 10 times of random numbers
#   eco_test_cast_ryu                               the same tests, eco_ryu
foreach(CAST_TARGET eco_test_cast eco_test_cast_ryu)
    add_executable(${CAST_TARGET} ${CAST_TEST_FILES})
    target_include_directories(${CAST_TARGET} PRIVATE
        ${PRJ_DIR}/inc
        ${TEST_3RD_DIRS})
    target_link_libraries(${CAST_TARGET} PRIVATE
        GTest::gtest
        GTest::gtest_main)
    set_target_properties(${CAST_TARGET} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})
endforeach()
target_compile_definitions(eco_test_cast_ryu PRIVATE eco_ryu)

# Dedicated test binary of string_input, format and printf, the vendored fmt
# and zmij are the oracles:
#   eco_test_format
#   ECO_TEST_SCALE=10 eco_test_format               10 times of random formats
add_executable(eco_test_format
    ${FORMAT_TEST_FILES}
    ${PRJ_DIR}/test/3rd/zmij/zmij.cc)
target_include_directories(eco_test_format PRIVATE
    ${PRJ_DIR}/inc
    ${TEST_3RD_DIRS})
target_link_libraries(eco_test_format PRIVATE GTest::gtest GTest::gtest_main)
set_target_properties(eco_test_format PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})

# Dedicated test binary of xml and yml:
#   eco_test_markup
#   ECO_TEST_SCALE=100 eco_test_markup              100 times of random texts
add_executable(eco_test_markup ${MARKUP_TEST_FILES})
target_include_directories(eco_test_markup PRIVATE ${PRJ_DIR}/inc)
target_link_libraries(eco_test_markup PRIVATE GTest::gtest GTest::gtest_main)
set_target_properties(eco_test_markup PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})

# Dedicated test binary of the performance (test/perf). It is always optimized,
# and NDEBUG is defined, or else the assertions of the libraries are measured:
#   eco_test_perf                                   all
#   eco_test_perf --gtest_filter=perf_format.*      eco::format against fmt
#   eco_test_perf --gtest_filter=cast_perf.*        cast
#   eco_test_perf --gtest_filter=perf_freelist.*    freelist, some minutes
find_package(Threads REQUIRED)
add_executable(eco_test_perf
    ${PRJ_DIR}/test/perf/cast/perf_cast.cpp
    ${PRJ_DIR}/test/perf/format/perf_format.cpp
    ${PRJ_DIR}/test/perf/lockfree/perf_freelist.cpp
    ${PRJ_DIR}/test/3rd/fmt/src/format.cc
    ${PRJ_DIR}/test/3rd/ryu_64/ryu_64.cc
    ${PRJ_DIR}/test/3rd/ryu/ref_d2d.c
    ${PRJ_DIR}/test/3rd/ryu/ref_f2d.c
    ${PRJ_DIR}/test/3rd/zmij/zmij.cc)
target_include_directories(eco_test_perf PRIVATE
    ${PRJ_DIR}/inc
    ${TEST_3RD_DIRS})
target_compile_definitions(eco_test_perf PRIVATE NDEBUG)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(eco_test_perf PRIVATE -O2)
endif()
target_link_libraries(eco_test_perf PRIVATE
    GTest::gtest
    GTest::gtest_main
    Threads::Threads)
set_target_properties(eco_test_perf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})
