cmake_minimum_required(VERSION 3.0.0) 

# project setting: name ver dir fmt
project(eco_test_unit VERSION ${VERSION})
set(PRJ_FMT "exe")
set(PRJ_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
set(PRJ_VER ${PRJ_DIR}/test/unit/version.h)
set(CPP_VER 17)

# src files: the tests of number and cast, they only depend on the headers.
# ref_d2d.c/ref_f2d.c are the wrappers of upstream ryu, ryu_64.cc is a
# baseline of the performance comparison.
set(CAST_TEST_FILES
    ${PRJ_DIR}/test/unit/test_number.cpp
    ${PRJ_DIR}/test/unit/cast/test_cast_def.cpp
    ${PRJ_DIR}/test/unit/cast/test_integer_to_string.cpp
    ${PRJ_DIR}/test/unit/cast/test_string_to_integer.cpp
    ${PRJ_DIR}/test/unit/cast/test_ryu_migration.cpp
    ${PRJ_DIR}/test/unit/cast/test_zmij_migration.cpp
    ${PRJ_DIR}/test/unit/cast/test_double_to_string.cpp
    ${PRJ_DIR}/test/unit/cast/test_string_to_double.cpp
    ${PRJ_DIR}/test/unit/cast/test_cast_perf.cpp
    ${PRJ_DIR}/test/unit/cast/ryu_64.cc
    ${PRJ_DIR}/test/unit/cast/ryu/ref_d2d.c
    ${PRJ_DIR}/test/unit/cast/ryu/ref_f2d.c
    ${PRJ_DIR}/test/unit/cast/zmij/zmij.cc)

# src files
set(SRC_FILES
    ${CAST_TEST_FILES}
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
    ${PRJ_DIR}/test/unit/cast
    ${PRJ_DIR}/test/unit/cast/ryu)
set(LINK_LIBS GTest::gtest GTest::gtest_main)

# The cast tests compare millions of random numbers and measure the
# performance. Debug builds compile them with -O2; Release builds keep the
# project-wide optimization flags.
if(CMAKE_BUILD_TYPE STREQUAL "Debug"
        OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang"
            AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        set_source_files_properties(${CAST_TEST_FILES}
            PROPERTIES COMPILE_FLAGS "-O2")
    endif()
endif()

# apply with cpp11
include(${PRJ_DIR}/inc/eco/pak/cmake/c++.cmake)

# Dedicated test binary of number and cast. The main eco_test_unit target
# currently has unrelated missing log/except/os symbols in this tree; this
# target keeps the cast tests runnable on its own:
#   eco_test_cast                                   correctness + performance
#   eco_test_cast --gtest_filter=-cast_perf.*       correctness only
#   eco_test_cast --gtest_filter=cast_perf.*        performance only
#   eco_test_cast --gtest_also_run_disabled_tests --gtest_filter=*exhaustive*
#   ECO_TEST_SCALE=10 eco_test_cast                 10 times of random numbers
#   eco_test_cast_ryu                               the same tests, eco_ryu
foreach(CAST_TARGET eco_test_cast eco_test_cast_ryu)
    add_executable(${CAST_TARGET} ${CAST_TEST_FILES})
    target_include_directories(${CAST_TARGET} PRIVATE
        ${PRJ_DIR}/inc
        ${PRJ_DIR}/test/unit/cast
        ${PRJ_DIR}/test/unit/cast/ryu)
    target_link_libraries(${CAST_TARGET} PRIVATE
        GTest::gtest
        GTest::gtest_main)
    set_target_properties(${CAST_TARGET} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})
endforeach()
target_compile_definitions(eco_test_cast_ryu PRIVATE eco_ryu)
