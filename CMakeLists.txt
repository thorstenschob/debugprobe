# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.12)

# build for the Raspberry Pi Debug Probe by default
# set(PICO_BOARD debug_probe CACHE STRING "Board type")

include(pico_sdk_import.cmake)
if (NOT DEFINED PICO_BOARD)
    set(PICO_BOARD "pico2_w" CACHE STRING "Board type")
endif()

# offer pico, pico2, and pico2_w as choices in the CMake cache.
# This allows the user to select the target board when configuring the project.
set_property(CACHE PICO_BOARD PROPERTY STRINGS pico pico2 pico2_w)

set(CMAKE_BUILD_TYPE RelWithDebInfo)

set(FREERTOS_KERNEL_PATH ${CMAKE_CURRENT_LIST_DIR}/freertos)
include(FreeRTOS_Kernel_import.cmake)

# FreeRTOS-Kernel's sources are INTERFACE sources, so they get compiled as
# part of this project's own target (inheriting its -Wall). These files
# emit harmless unused-variable warnings we cannot fix in place (vendored
# freertos submodule) - suppress just for them, not project-wide.
set_source_files_properties(
        ${FREERTOS_KERNEL_PATH}/tasks.c
        PROPERTIES COMPILE_OPTIONS "-Wno-unused-variable"
)
set_source_files_properties(
        ${FREERTOS_KERNEL_PATH}/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/non_secure/port.c
        PROPERTIES COMPILE_OPTIONS "-Wno-unused-but-set-variable"
)

project(debugprobe)

pico_sdk_init()

option(USB_DAP_ENABLE "Build the original CMSIS-DAP firmware variant" ON)

# PROBE_RESET_INTERFACE_ENABLE defaults to OFF when USB_DAP_ENABLE=ON and to ON
# otherwise. Confirmed on real pico2_w hardware: Probe (DAP Vendor interface)
# + 3xCDC + Reset interface together break Windows' USB driver binding
# (libusb_open "Access denied") - removing Reset while USB_DAP_ENABLE=ON is
# the fix; WIP
if (USB_DAP_ENABLE)
    option(PROBE_RESET_INTERFACE_ENABLE "Include the pico_usb_reset BOOTSEL-via-vendor-interface in the USB descriptor" OFF)
else ()
    option(PROBE_RESET_INTERFACE_ENABLE "Include the pico_usb_reset BOOTSEL-via-vendor-interface in the USB descriptor" ON)
endif ()

add_executable(debugprobe
        src/probe_config.c
        src/main.c
        src/usb_descriptors.c
        src/probe.c
        src/cdc_uart_dut.c
        src/cdc_uart_ate.c
        src/i2c_bridge.c
        src/get_serial.c
)

target_compile_definitions(debugprobe PRIVATE
        USB_DAP_ENABLE=$<BOOL:${USB_DAP_ENABLE}>
        PROBE_RESET_INTERFACE_ENABLE=$<BOOL:${PROBE_RESET_INTERFACE_ENABLE}>
)

if (USB_DAP_ENABLE)
    target_sources(debugprobe PRIVATE
            src/sw_dp_pio.c
            src/tusb_edpt_handler.c
            CMSIS_DAP/CMSIS/DAP/Firmware/Source/DAP.c
            CMSIS_DAP/CMSIS/DAP/Firmware/Source/JTAG_DP.c
            CMSIS_DAP/CMSIS/DAP/Firmware/Source/DAP_vendor.c
            CMSIS_DAP/CMSIS/DAP/Firmware/Source/SWO.c
            #CMSIS_DAP/CMSIS/DAP/Firmware/Source/SW_DP.c
            )

    target_include_directories(debugprobe PRIVATE
            CMSIS_DAP/CMSIS/DAP/Firmware/Include/
            CMSIS_DAP/CMSIS/Core/Include/
            )
endif ()

target_include_directories(debugprobe PRIVATE
        include/
        )

target_compile_options(debugprobe PRIVATE -Wall)

pico_generate_pio_header(debugprobe ${CMAKE_CURRENT_LIST_DIR}/src/probe.pio)
pico_generate_pio_header(debugprobe ${CMAKE_CURRENT_LIST_DIR}/src/probe_oen.pio)

target_include_directories(debugprobe PRIVATE src)

# add version
add_custom_target(version
        ${CMAKE_SOURCE_DIR}/get-version.sh
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

target_include_directories(debugprobe PRIVATE
        ${CMAKE_BINARY_DIR}/generated
        )

add_dependencies(debugprobe version)

target_compile_definitions (debugprobe PRIVATE
	PICO_RP2040_USB_DEVICE_ENUMERATION_FIX=1
)

if (PROBE_RESET_INTERFACE_ENABLE)
    target_compile_definitions(debugprobe PRIVATE
        PICO_ENABLE_USB_RESET_VIA_VENDOR_INTERFACE=1
    )
endif ()

if (NOT PICO_BOARD STREQUAL "debug_probe")
    if (USB_DAP_ENABLE)
        set_target_properties(debugprobe PROPERTIES
            OUTPUT_NAME "debugprobe_on_${PICO_BOARD}"
        )
    else ()
        set_target_properties(debugprobe PROPERTIES
            OUTPUT_NAME "probeCDC_on_${PICO_BOARD}"
        )
    endif ()
endif ()

target_link_libraries(debugprobe PRIVATE
        pico_multicore
        pico_stdlib
        pico_usb_reset
        pico_unique_id
        tinyusb_device
        tinyusb_board
        hardware_i2c
        hardware_pio
        hardware_dma
        hardware_irq
        hardware_clocks
        FreeRTOS-Kernel
        FreeRTOS-Kernel-Heap1
)

pico_set_binary_type(debugprobe copy_to_ram)

pico_add_extra_outputs(debugprobe)
