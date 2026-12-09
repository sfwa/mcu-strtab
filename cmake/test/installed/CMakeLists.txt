cmake_minimum_required(VERSION 3.16)
project(mcu_strtab_installed_consumer LANGUAGES CXX)

find_package(mcu_strtab REQUIRED CONFIG)

if(mcu_strtab_VERSION_PRERELEASE STREQUAL "")
    find_package(mcu_strtab ${mcu_strtab_VERSION_MAJOR}.${mcu_strtab_VERSION_MINOR} REQUIRED CONFIG)
else()
    find_package(mcu_strtab ${mcu_strtab_VERSION} QUIET CONFIG)
    if(mcu_strtab_FOUND)
        message(FATAL_ERROR
            "Pre-release ${mcu_strtab_VERSION}-${mcu_strtab_VERSION_PRERELEASE} must not satisfy find_package(mcu_strtab ${mcu_strtab_VERSION})")
    endif()
    find_package(mcu_strtab REQUIRED CONFIG)
endif()

add_executable(consumer_installed ../consumer.cpp)
target_link_libraries(consumer_installed PRIVATE mcu_strtab::mcu_strtab)

enable_testing()
add_test(NAME consumer_installed COMMAND consumer_installed)
