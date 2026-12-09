# SPDX-License-Identifier: MIT

if(CONFIG_SFWA_MCU_STRTAB)
    zephyr_include_directories(../include)
    zephyr_library_named(sfwa_mcu_strtab)
    zephyr_library_sources(../src/runtime.cpp)
    zephyr_library_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
    )
endif()
