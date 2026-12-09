#ifndef MCU_STRTAB_VERSION_HPP
#define MCU_STRTAB_VERSION_HPP

// Single source of truth for sfwa/mcu-strtab semantic version numbers.
// Read by cmake/ReadVersion.cmake and verified against library.json and
// idf_component.yml in CI.
//
// @implements CON-STRTAB-002

#define MCU_STRTAB_VERSION_MAJOR 1
#define MCU_STRTAB_VERSION_MINOR 0
#define MCU_STRTAB_VERSION_PATCH 0
#define MCU_STRTAB_VERSION_PRERELEASE "dev"
#define MCU_STRTAB_VERSION_STRING "1.0.0-dev"

#endif
