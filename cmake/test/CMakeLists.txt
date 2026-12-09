cmake_minimum_required(VERSION 3.16)
project(mcu_strtab_consumer LANGUAGES CXX)

add_subdirectory(../.. mcu_strtab)

add_executable(consumer consumer.cpp)
target_link_libraries(consumer PRIVATE mcu_strtab::mcu_strtab)

enable_testing()
add_test(NAME consumer COMMAND consumer)
