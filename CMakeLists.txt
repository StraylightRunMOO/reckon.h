cmake_minimum_required(VERSION 3.16)
project(reckon VERSION 0.1.0 LANGUAGES C)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(RECKON_TOP_LEVEL OFF)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(RECKON_TOP_LEVEL ON)
endif()
option(RECKON_BUILD_TESTS "Build tests" ${RECKON_TOP_LEVEL})
option(RECKON_BUILD_EXAMPLES "Build examples" ${RECKON_TOP_LEVEL})
option(RECKON_BUILD_BENCHMARKS "Build benchmarks" OFF)
option(RECKON_SANITIZE "Enable ASan and UBSan on project targets" OFF)
set(RECKON_C_STANDARD 11 CACHE STRING "C standard for implementation (99 or 11)")
set_property(CACHE RECKON_C_STANDARD PROPERTY STRINGS 99 11)
if(NOT RECKON_C_STANDARD MATCHES "^(99|11)$")
    message(FATAL_ERROR "RECKON_C_STANDARD must be 99 or 11")
endif()

add_library(reckon_headers INTERFACE)
add_library(reckon::headers ALIAS reckon_headers)
set_target_properties(reckon_headers PROPERTIES EXPORT_NAME headers)
target_include_directories(reckon_headers INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(reckon_headers INTERFACE c_std_99)
if(UNIX OR MINGW)
    target_link_libraries(reckon_headers INTERFACE m)
endif()

function(reckon_configure target)
    set_target_properties(${target} PROPERTIES
        C_STANDARD ${RECKON_C_STANDARD} C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -pedantic -Wall -Wextra -Werror -ffp-contract=off)
        if(RECKON_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        endif()
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
    endif()
endfunction()

add_library(reckon STATIC src/reckon.c)
add_library(reckon::reckon ALIAS reckon)
target_link_libraries(reckon PUBLIC reckon_headers)
reckon_configure(reckon)

if(RECKON_BUILD_TESTS)
    enable_testing()
    add_executable(reckon_tests tests/test_reckon.c)
    target_link_libraries(reckon_tests PRIVATE reckon::headers)
    reckon_configure(reckon_tests)
    add_test(NAME reckon.tests COMMAND reckon_tests)
    if(UNIX)
        find_package(Threads REQUIRED)
        add_executable(reckon_threads tests/test_threads.c)
        target_link_libraries(reckon_threads PRIVATE reckon::reckon Threads::Threads)
        reckon_configure(reckon_threads)
        add_test(NAME reckon.threads COMMAND reckon_threads)
    endif()
endif()

if(RECKON_BUILD_EXAMPLES)
    foreach(example calculator conversion custom)
        add_executable(reckon_${example} examples/${example}.c)
        target_link_libraries(reckon_${example} PRIVATE reckon::reckon)
        reckon_configure(reckon_${example})
        if(RECKON_BUILD_TESTS)
            add_test(NAME reckon.example.${example} COMMAND reckon_${example})
        endif()
    endforeach()
endif()

if(RECKON_BUILD_BENCHMARKS)
    add_executable(reckon_bench bench/bench_reckon.c bench/native.c)
    target_link_libraries(reckon_bench PRIVATE reckon::reckon)
    reckon_configure(reckon_bench)
endif()

install(FILES include/reckon.h include/reckon_typed.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS reckon reckon_headers EXPORT reckonTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(EXPORT reckonTargets NAMESPACE reckon:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/reckon)
configure_package_config_file(cmake/reckonConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/reckonConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/reckon)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/reckonConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/reckonConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/reckonConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/reckon)
