cmake_minimum_required(VERSION 3.12)

# which hardware: "pico" (a pico in the pico 2 pi adapter with the bonnets, the
# default) or "custom" (hardware/stewie-board, rp2350b). use a separate build
# dir per board, e.g.  mkdir build-custom && cd build-custom && cmake -DSTEWIE_BOARD=custom ..
set(STEWIE_BOARD "pico" CACHE STRING "target hardware: pico or custom")
set_property(CACHE STEWIE_BOARD PROPERTY STRINGS pico custom)
if(STEWIE_BOARD STREQUAL "custom")
    set(PICO_BOARD stewie_board)
    set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
elseif(NOT STEWIE_BOARD STREQUAL "pico")
    message(FATAL_ERROR "STEWIE_BOARD must be pico or custom, not ${STEWIE_BOARD}")
endif()

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(stewie C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

add_compile_definitions(RASPBERRY_PICO)
if(STEWIE_BOARD STREQUAL "custom")
    add_compile_definitions(STEWIE_BOARD_CUSTOM)
endif()

pico_sdk_init()

add_executable(${PROJECT_NAME}
    pico/portable.c
    pico/audio.c
    main.c
    display.c
    flippers.c
    game.c
    lamps.c
    sounds.c
    is31fl3731.c
    stewie-lamps.c
    switches.c
    timers.c
)

# the pico build drives the lamp matrix data through an mcp23017, the custom
# board has it on gpio (see stewie-lamps.c, pico/matrix.c)
if(STEWIE_BOARD STREQUAL "pico")
    target_sources(${PROJECT_NAME} PRIVATE mcp23017.c)
else()
    # the custom board scans the lamp matrix with a pio state machine and dma
    target_sources(${PROJECT_NAME} PRIVATE pico/matrix.c pd.c)
    target_link_libraries(${PROJECT_NAME} hardware_adc) # vbus, flipper pwm scaling
    pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/pico/matrix.pio)
endif()

# sound clips: resampled from sounds/*.wav (not in git) into flash
set(SOUND_CLIPS_C ${CMAKE_CURRENT_BINARY_DIR}/sound_clips.c)
file(GLOB SOUND_WAVS ${CMAKE_CURRENT_LIST_DIR}/sounds/*.wav)
add_custom_command(
    OUTPUT ${SOUND_CLIPS_C}
    COMMAND python3 ${CMAKE_CURRENT_LIST_DIR}/tools/mksounds.py ${CMAKE_CURRENT_LIST_DIR}/sounds ${SOUND_CLIPS_C}
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/tools/mksounds.py ${SOUND_WAVS}
)
target_sources(${PROJECT_NAME} PRIVATE ${SOUND_CLIPS_C})
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/pico)

pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/pico/i2s.pio)

pico_add_extra_outputs(${PROJECT_NAME})

target_link_libraries(${PROJECT_NAME} 
    pico_stdlib
    hardware_pwm
    hardware_i2c
    hardware_pio
    hardware_dma
)

# switch to USB CDC (USB serial)
pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

# flash over USB without BOOTSEL (needs the running firmware to have USB stdio)
add_custom_target(flash
    COMMAND picotool load -f -x $<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.uf2
    DEPENDS ${PROJECT_NAME}
)
