cmake_minimum_required(VERSION 3.24)

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m0plus)

file(GLOB XC32_GCC_CANDIDATES "/Applications/microchip/xc32/*/bin/xc32-gcc")
list(SORT XC32_GCC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
list(GET XC32_GCC_CANDIDATES 0 XC32_GCC)

if(NOT XC32_GCC)
    message(FATAL_ERROR "XC32 compiler not found. Install MPLAB XC32 under /Applications/microchip/xc32.")
endif()

get_filename_component(XC32_BIN_DIR "${XC32_GCC}" DIRECTORY)
set(CMAKE_C_COMPILER "${XC32_GCC}" CACHE FILEPATH "XC32 C compiler" FORCE)
set(CMAKE_ASM_COMPILER "${XC32_GCC}" CACHE FILEPATH "XC32 ASM compiler" FORCE)
set(CMAKE_OBJCOPY "${XC32_BIN_DIR}/xc32-objcopy" CACHE FILEPATH "XC32 objcopy" FORCE)
set(XC32_BIN2HEX "${XC32_BIN_DIR}/xc32-bin2hex" CACHE FILEPATH "XC32 bin2hex" FORCE)

project(SAM_L_Project LANGUAGES C ASM)

add_custom_target(sync_rtc_mac_time ALL
    COMMAND "${CMAKE_COMMAND}"
            "-DOUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/config/rtc_mac_time.h"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_rtc_mac_time.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/config/rtc_mac_time.h"
    COMMENT "Generating RTC time header from macOS local time"
)

set(MCU ATSAML21J18B)
set(PACK_ROOT "$ENV{HOME}/.mchp_packs" CACHE PATH "Microchip pack repository")
set(SAML21_DFP_VERSION "3.8.229" CACHE STRING "Microchip SAML21_DFP version")
set(CMSIS_VERSION "6.3.0" CACHE STRING "ARM CMSIS pack version")
set(SAML21_DFP_DIR "${PACK_ROOT}/Microchip/SAML21_DFP/${SAML21_DFP_VERSION}/saml21b")
set(CMSIS_CORE_DIR "${PACK_ROOT}/ARM/CMSIS/${CMSIS_VERSION}/CMSIS/Core/Include")
set(XC32_MCU_FLAGS
    -mprocessor=${MCU}
    -mdfp=${SAML21_DFP_DIR}
)

foreach(REQUIRED_PATH IN ITEMS "${SAML21_DFP_DIR}" "${CMSIS_CORE_DIR}")
    if(NOT EXISTS "${REQUIRED_PATH}")
        message(FATAL_ERROR "Required pack path not found: ${REQUIRED_PATH}")
    endif()
endforeach()

add_executable(default
    app/display_app.c
    app/host_comm.c
    bsp/gpio.c
    bsp/spi.c
    bsp/uart.c
    bsp/usb_cdc.c
    drivers/st7789/st7789.c
    main.c
    system/rtc_clock.c
    system/timebase.c
    device/startup_saml21j18b.c
    device/system_saml21j18b.c
)
add_dependencies(default sync_rtc_mac_time)

target_include_directories(default PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/app"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp"
    "${CMAKE_CURRENT_SOURCE_DIR}/config"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/st7789"
    "${CMAKE_CURRENT_SOURCE_DIR}/system"
    "${SAML21_DFP_DIR}/include"
    "${CMSIS_CORE_DIR}"
)

target_compile_options(default PRIVATE
    ${XC32_MCU_FLAGS}
    -g3
    -O0
    -ffunction-sections
    -fdata-sections
)

target_compile_definitions(default PRIVATE
    __SAML21J18B__
)

target_link_options(default PRIVATE
    ${XC32_MCU_FLAGS}
    -nostartfiles
    -Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/device/saml21j18b_flash.ld
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/default.map
    -Wl,--gc-sections
)

set_target_properties(default PROPERTIES
    OUTPUT_NAME default
    SUFFIX .elf
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/out/SAM_L_Project"
)

add_custom_command(TARGET default POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/out/SAM_L_Project"
    COMMAND "${CMAKE_OBJCOPY}" -O ihex "$<TARGET_FILE:default>" "${CMAKE_CURRENT_SOURCE_DIR}/out/SAM_L_Project/default.hex"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:default>" "${CMAKE_CURRENT_SOURCE_DIR}/out/SAM_L_Project/default.bin"
    COMMENT "Generating default.hex and default.bin"
)
