set(SAM_L_Project_default_bin_file
    "${SAM_L_Project_default_output_dir}/${SAM_L_Project_default_image_base_name}.bin")

add_custom_target(SAM_L_Project_sync_rtc_mac_time ALL
    COMMAND "${CMAKE_COMMAND}"
            "-DOUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/../../../config/rtc_mac_time.h"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/generate_rtc_mac_time.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../config/rtc_mac_time.h"
    COMMENT "Generating RTC time header from macOS local time")

add_dependencies(SAM_L_Project_default_default_XC32_compile SAM_L_Project_sync_rtc_mac_time)

target_sources(SAM_L_Project_default_default_XC32_compile PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../app/host_comm.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../bsp/usb_cdc.c")

add_custom_target(SAM_L_Project_default_Bin ALL
    COMMAND "${OBJCOPY}" -O binary
            -j .vectors -j ".text*" -j ".dinit*" -j ".rodata*"
            "${SAM_L_Project_default_full_path_to_image}"
            "${SAM_L_Project_default_bin_file}"
    BYPRODUCTS "${SAM_L_Project_default_bin_file}"
    DEPENDS "${SAM_L_Project_default_full_path_to_image}"
    COMMENT "Convert built file to .bin")
