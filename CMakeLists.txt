cmake_minimum_required(VERSION 3.16)
project(OblivoneSort VERSION 3.1.0 LANGUAGES CXX)

include(CMakePackageConfigHelpers)

add_library(oblivone INTERFACE)
target_include_directories(oblivone INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(oblivone INTERFACE cxx_std_17)

if(MSVC)
    target_compile_options(oblivone INTERFACE /utf-8 /W4)
else()
    target_compile_options(oblivone INTERFACE -Wall -Wextra)
endif()

include(CTest)
find_package(Threads REQUIRED)

add_library(oblivone_parallel INTERFACE)
target_link_libraries(oblivone_parallel INTERFACE oblivone Threads::Threads)
set_target_properties(oblivone_parallel PROPERTIES EXPORT_NAME parallel)

# Experimental 2.0 advanced scheduler. Not installed yet.
add_library(oblivone_advanced INTERFACE)
target_link_libraries(oblivone_advanced INTERFACE oblivone Threads::Threads)

option(OBLIVONE_BUILD_BENCHMARKS "Build local benchmarks" OFF)
if(OBLIVONE_BUILD_BENCHMARKS)
    set(OBLIVONE_PREVIOUS_INCLUDE "" CACHE PATH "Optional 3.0.0 include directory for paired benchmarks")
    if(OBLIVONE_PREVIOUS_INCLUDE)
        add_library(oblivone_previous OBJECT bench/previous.cpp)
        target_include_directories(oblivone_previous PRIVATE "${OBLIVONE_PREVIOUS_INCLUDE}")
        target_compile_features(oblivone_previous PRIVATE cxx_std_17)
        target_link_libraries(oblivone_previous PRIVATE Threads::Threads)
        if(MSVC)
            target_compile_options(oblivone_previous PRIVATE /utf-8)
        endif()
        add_executable(bench_versions bench/bench_versions.cpp $<TARGET_OBJECTS:oblivone_previous>)
        target_link_libraries(bench_versions PRIVATE oblivone_parallel)
    endif()

    add_executable(bench_positions bench/bench_positions.cpp)
    target_link_libraries(bench_positions PRIVATE oblivone)

    add_executable(bench_standard bench/bench_standard.cpp)
    target_link_libraries(bench_standard PRIVATE oblivone)

    add_executable(bench_cache bench/bench_cache.cpp)
    target_link_libraries(bench_cache PRIVATE oblivone)

    add_executable(bench_parallel bench/bench_parallel.cpp)
    target_link_libraries(bench_parallel PRIVATE oblivone_parallel)

    add_executable(bench_advanced bench/bench_advanced.cpp)
    target_link_libraries(bench_advanced PRIVATE oblivone_advanced oblivone_parallel)
endif()

if(BUILD_TESTING)
    add_executable(test_workspace tests/test_workspace.cpp)
    target_link_libraries(test_workspace PRIVATE oblivone_parallel)
    add_test(NAME test_workspace COMMAND test_workspace)

    add_executable(test_local_ranges tests/test_local_ranges.cpp)
    target_link_libraries(test_local_ranges PRIVATE oblivone_parallel)
    add_test(NAME test_local_ranges COMMAND test_local_ranges)

    add_executable(test_shortcuts tests/test_shortcuts.cpp)
    target_link_libraries(test_shortcuts PRIVATE oblivone_parallel)
    add_test(NAME test_shortcuts COMMAND test_shortcuts)

    add_executable(test_positions tests/test_positions.cpp)
    target_link_libraries(test_positions PRIVATE oblivone_parallel)
    add_test(NAME test_positions COMMAND test_positions)

    add_executable(test_regressions tests/test_regressions.cpp)
    target_link_libraries(test_regressions PRIVATE oblivone_advanced oblivone_parallel)
    add_test(NAME test_regressions COMMAND test_regressions)

    add_executable(test_sort tests/test_sort.cpp)
    target_link_libraries(test_sort PRIVATE oblivone)
    add_test(NAME test_sort COMMAND test_sort)

    add_executable(fuzz_sort tests/fuzz_sort.cpp)
    target_link_libraries(fuzz_sort PRIVATE oblivone)
    add_test(NAME fuzz_sort COMMAND fuzz_sort 20000)

    add_executable(test_cache tests/test_cache.cpp)
    target_link_libraries(test_cache PRIVATE oblivone)
    add_test(NAME test_cache COMMAND test_cache)

    add_executable(fuzz_cache tests/fuzz_cache.cpp)
    target_link_libraries(fuzz_cache PRIVATE oblivone)
    add_test(NAME fuzz_cache COMMAND fuzz_cache 20000)

    add_executable(test_parallel tests/test_parallel.cpp)
    target_link_libraries(test_parallel PRIVATE oblivone_parallel)
    add_test(NAME test_parallel COMMAND test_parallel)

    add_executable(test_advanced tests/test_advanced.cpp)
    target_link_libraries(test_advanced PRIVATE oblivone_advanced)
    add_test(NAME test_advanced COMMAND test_advanced)

    add_executable(fuzz_advanced tests/fuzz_advanced.cpp)
    target_link_libraries(fuzz_advanced PRIVATE oblivone_advanced)
    add_test(NAME fuzz_advanced COMMAND fuzz_advanced 1000 1)

    add_executable(fuzz_parallel tests/fuzz_parallel.cpp)
    target_link_libraries(fuzz_parallel PRIVATE oblivone_parallel)
    add_test(NAME fuzz_parallel COMMAND fuzz_parallel 2000)
endif()

install(DIRECTORY include/ DESTINATION include
    PATTERN "advanced" EXCLUDE)
install(TARGETS oblivone oblivone_parallel EXPORT oblivoneTargets
    INCLUDES DESTINATION include)
install(EXPORT oblivoneTargets
    FILE oblivoneTargets.cmake
    NAMESPACE oblivone::
    DESTINATION lib/cmake/oblivone)

install(FILES LICENSE NOTICE AUTHORS DESTINATION share/doc/oblivone)

configure_package_config_file(
    cmake/oblivoneConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/oblivoneConfig.cmake"
    INSTALL_DESTINATION lib/cmake/oblivone)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/oblivoneConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/oblivoneConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/oblivoneConfigVersion.cmake"
    DESTINATION lib/cmake/oblivone)
