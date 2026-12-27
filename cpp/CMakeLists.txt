cmake_minimum_required(VERSION 3.20)
project(AeroDataForge VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(AERODATA_COVERAGE "Build C++ core with coverage instrumentation" OFF)
option(AERODATA_BUILD_TESTS "Build the GoogleTest suite" ON)

# ---------------------------------------------------------------------------
# Vendored SQLite (amalgamation, R-tree enabled). Third-party code is silenced
# so that -Werror applies to AeroDataForge sources only.
# ---------------------------------------------------------------------------
add_library(sqlite3_vendor STATIC third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3_vendor PUBLIC third_party/sqlite)
target_compile_definitions(sqlite3_vendor PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_ENABLE_RTREE=1
    SQLITE_OMIT_LOAD_EXTENSION=1
    SQLITE_DQS=0)
target_compile_options(sqlite3_vendor PRIVATE -w)

add_library(aerodata_core STATIC
    src/version.cpp
    src/types.cpp
    src/validation.cpp
    src/nasr_parser.cpp
    src/nasr_subscription.cpp
    src/wx_decoder.cpp
    src/json_io.cpp
    src/geo.cpp
    src/airspace.cpp
    src/sqlite.cpp
    src/spatial_index.cpp
    src/bench.cpp
    src/sha256.cpp
    src/publish.cpp
)
target_include_directories(aerodata_core PUBLIC include)
target_include_directories(aerodata_core PUBLIC third_party)
target_link_libraries(aerodata_core PUBLIC sqlite3_vendor)
target_compile_options(aerodata_core PRIVATE -Wall -Wextra -Werror)
target_compile_features(aerodata_core PUBLIC cxx_std_17)

if(AERODATA_COVERAGE)
    target_compile_options(aerodata_core PRIVATE --coverage -O0 -g)
    target_link_options(aerodata_core PUBLIC --coverage)
endif()

add_executable(aerodata src/main.cpp)
target_link_libraries(aerodata PRIVATE aerodata_core)
target_compile_options(aerodata PRIVATE -Wall -Wextra -Werror)

if(AERODATA_BUILD_TESTS)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/googletest EXCLUDE_FROM_ALL)

    enable_testing()
    find_package(Threads REQUIRED)
    add_executable(aerodata_tests
        tests/smoke_test.cpp
        tests/parser_test.cpp
        tests/subscription_test.cpp
        tests/wx_test.cpp
        tests/validation_test.cpp
        tests/geo_test.cpp
        tests/spatial_test.cpp
        tests/publish_test.cpp
    )
    target_link_libraries(aerodata_tests PRIVATE aerodata_core GTest::gtest_main Threads::Threads)
    target_compile_options(aerodata_tests PRIVATE -Wall -Wextra -Werror)
    target_include_directories(aerodata_tests PRIVATE third_party)
    target_compile_definitions(aerodata_tests PRIVATE
        AERODATA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data/fixtures")
    if(AERODATA_COVERAGE)
        target_compile_options(aerodata_tests PRIVATE --coverage -O0 -g)
        target_link_options(aerodata_tests PRIVATE --coverage)
    endif()
    include(GoogleTest)
    gtest_discover_tests(aerodata_tests
        PROPERTIES TIMEOUT 120
        DISCOVERY_TIMEOUT 30)
endif()

install(TARGETS aerodata RUNTIME DESTINATION bin)
