# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico_w CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(POVdisc01 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable. Default name is the project name, version 0.1

add_executable(POVdisc01 
    POVdisc01.cpp 
    dotstar_driver.cpp
    polar_canvas.cpp
    scenes.cpp
)

pico_generate_pio_header(POVdisc01 ${CMAKE_CURRENT_LIST_DIR}/dotstar.pio)

pico_set_program_name(POVdisc01 "POVdisc01")
pico_set_program_version(POVdisc01 "0.1")

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(POVdisc01 0)
pico_enable_stdio_usb(POVdisc01 1)

# Add the standard library to the build
target_link_libraries(POVdisc01
    pico_stdlib
    pico_cyw43_arch_lwip_threadsafe_background
    )

target_compile_definitions(POVdisc01 PRIVATE
    DEFAULT_NTP_SERVER="pool.ntp.org"
    )

# Add the standard include files to the build
target_include_directories(POVdisc01 PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(POVdisc01
    pico_stdlib
    hardware_pio
    hardware_dma
    pico_cyw43_arch_lwip_threadsafe_background
    pico_lwip_sntp
)

pico_add_extra_outputs(POVdisc01)

