cmake_minimum_required(VERSION 3.12)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(stewie C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

add_compile_definitions(RASPBERRY_PICO)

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
    mcp23017.c
    is31fl3731.c
    stewie-lamps.c
    switches.c
    timers.c
)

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
