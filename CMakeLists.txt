cmake_minimum_required(VERSION 3.16)

# When included as an ESP-IDF component (via idf_component.yml, components/, or
# EXTRA_COMPONENT_DIRS), register with idf_component_register() and return before
# defining standalone CMake project/install targets. Guard on COMPONENT_DIR
# matching this directory so add_subdirectory() from another ESP-IDF component
# still receives the standard CMake library targets below.
if(ESP_PLATFORM AND DEFINED COMPONENT_DIR)
    get_filename_component(_mcu_strtab_comp_dir "${COMPONENT_DIR}" REALPATH)
    get_filename_component(_mcu_strtab_cur_dir "${CMAKE_CURRENT_LIST_DIR}" REALPATH)
    if(_mcu_strtab_comp_dir STREQUAL _mcu_strtab_cur_dir)
        idf_component_register(
            SRCS "src/runtime.cpp"
            INCLUDE_DIRS "include"
        )
        if(NOT CMAKE_BUILD_EARLY_EXPANSION)
            target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
            target_compile_options(${COMPONENT_LIB} PRIVATE
                -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion
                -fno-exceptions -fno-rtti -fno-threadsafe-statics
            )
        endif()
        return()
    endif()
endif()

# Single source of truth for version: include/mcu_strtab/version.hpp.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/ReadVersion.cmake)
read_version(
    ${CMAKE_CURRENT_LIST_DIR}/include/mcu_strtab/version.hpp
    MCU_STRTAB
    mcu_strtab_version
    mcu_strtab_version_prerelease
)

project(mcu_strtab VERSION ${mcu_strtab_version} LANGUAGES CXX)

set(_mcu_strtab_standalone OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_mcu_strtab_standalone ON)
endif()

set(_mcu_strtab_default_build_tests OFF)
if(_mcu_strtab_standalone AND NOT CMAKE_CROSSCOMPILING)
    set(_mcu_strtab_default_build_tests ON)
endif()

include(GNUInstallDirs)

option(MCU_STRTAB_BUILD_TESTS "Build mcu-strtab unit tests" "${_mcu_strtab_default_build_tests}")
option(MCU_STRTAB_BUILD_EXAMPLES "Build mcu-strtab examples" OFF)
option(MCU_STRTAB_BUILD_BENCHMARKS "Build mcu-strtab benchmarks" OFF)
option(MCU_STRTAB_INSTALL "Generate install rules and mcu_strtab CMake package" "${_mcu_strtab_standalone}")
option(MCU_STRTAB_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Core static library containing the shared non-templated runtime.
add_library(mcu_strtab STATIC src/runtime.cpp)
add_library(mcu_strtab::mcu_strtab ALIAS mcu_strtab)

target_compile_features(mcu_strtab PUBLIC cxx_std_17)
set_target_properties(mcu_strtab PROPERTIES
    CXX_EXTENSIONS OFF
    EXPORT_NAME mcu_strtab
)

target_include_directories(mcu_strtab
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(mcu_strtab PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion
        -Wundef
    )
    if(MCU_STRTAB_WARNINGS_AS_ERRORS)
        target_compile_options(mcu_strtab PRIVATE -Werror)
    endif()
endif()

# Unit tests
if(MCU_STRTAB_BUILD_TESTS)
    enable_testing()
    add_executable(test_mcu_strtab tests/test_mcu_strtab.cpp)
    target_link_libraries(test_mcu_strtab PRIVATE mcu_strtab::mcu_strtab)
    target_compile_features(test_mcu_strtab PRIVATE cxx_std_17)
    set_target_properties(test_mcu_strtab PROPERTIES CXX_EXTENSIONS OFF)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        target_compile_options(test_mcu_strtab PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wconversion
            -Wsign-conversion
        )
        if(MCU_STRTAB_WARNINGS_AS_ERRORS)
            target_compile_options(test_mcu_strtab PRIVATE -Werror)
        endif()
    endif()

    set(_mcu_strtab_test_cases
        test_fnv1a_32
        test_raw_runtime
        test_byte_token_rt
        test_lookup_modes
        test_builder_core
        test_dict_mining
        test_auto_policy
        test_small_and_auto
        test_airside_220
        test_wide_u16_ids
    )
    foreach(_tc IN LISTS _mcu_strtab_test_cases)
        add_test(NAME ${_tc} COMMAND test_mcu_strtab ${_tc})
    endforeach()
endif()

# Example
if(MCU_STRTAB_BUILD_EXAMPLES)
    add_executable(mcu_strtab_example_basic examples/basic_params.cpp)
    target_link_libraries(mcu_strtab_example_basic PRIVATE mcu_strtab::mcu_strtab)
    target_compile_features(mcu_strtab_example_basic PRIVATE cxx_std_17)
    set_target_properties(mcu_strtab_example_basic PROPERTIES CXX_EXTENSIONS OFF)
endif()

# Standalone host benchmark
if(MCU_STRTAB_BUILD_BENCHMARKS)
    add_executable(bench_mcu_strtab benchmarks/bench_mcu_strtab.cpp)
    target_link_libraries(bench_mcu_strtab PRIVATE mcu_strtab::mcu_strtab)
    target_compile_features(bench_mcu_strtab PRIVATE cxx_std_17)
    set_target_properties(bench_mcu_strtab PROPERTIES CXX_EXTENSIONS OFF)
endif()

# Install & CMake config package
if(MCU_STRTAB_INSTALL)
    include(CMakePackageConfigHelpers)

    install(TARGETS mcu_strtab
        EXPORT mcu_strtabTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    install(DIRECTORY include/mcu_strtab
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/mcu_strtab
    )

    install(EXPORT mcu_strtabTargets
        FILE mcu_strtabTargets.cmake
        NAMESPACE mcu_strtab::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mcu_strtab
    )

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/mcu_strtabConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mcu_strtab
    )

    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabBasicConfigVersion.cmake
        VERSION ${mcu_strtab_version}
        COMPATIBILITY SameMajorVersion
    )

    set(package_name mcu_strtab)
    set(package_version "${mcu_strtab_version}")
    set(package_prerelease "${mcu_strtab_version_prerelease}")
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConfigVersion.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabConfigVersion.cmake
        @ONLY
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabConfigVersion.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/mcu_strtabBasicConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mcu_strtab
    )
endif()
