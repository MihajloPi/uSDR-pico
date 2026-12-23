# Generated Cmake Pico project file
#
# After changing this file, empty the build folder and execute from there:  
#     cmake -G "Ninja" ..
#

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Pull in Raspberry Pi Pico SDK (must be before project)
# The SDK location is taken from the PICO_SDK_PATH environment variable, or from
#     cmake -DPICO_SDK_PATH=<path> ..
# Without an installed SDK, use -DPICO_SDK_FETCH_FROM_GIT=1 to download it.
include(pico_sdk_import.cmake)

project(uSDR-Pico C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Sources are in src/ (fonts in src/fonts/), headers in inc/
#
# Add executable. Default name is the project name, version 0.1
# main.cpp	main loop and initialisation of the software
# lcd.cpp	LCD driver for the ILI9341 controller
# si5351.cpp	The drivers for setting output frequency and phase in the SI5351 chip
# i2c_device.cpp	Transfers on the I2C bus, used by the SI5351 and relay drivers
# dsp.cpp	Sampling, level detection and control of the signal processing
# fft_engine.cpp	Signal processing in the frequency domain
# time_engine.cpp	Signal processing in the time domain (select in inc/usdr.h)
# fix_fft.cpp	The FFT transformations in fixed point format
# hmi.cpp	All user interaction, controlling freq, modulation, levels, etc
# monitor.cpp	A tty shell on a serial interface
# settings_store.cpp	Keeps the settings in flash memory
# relay.cpp	Switching for the band filter and attenuator relays
# font*.cpp	Graphical character fonts
add_executable(uSDR-Pico 
	src/main.cpp
	src/lcd.cpp
	src/si5351.cpp
	src/dsp.cpp
	src/fft_engine.cpp
	src/time_engine.cpp
	src/i2c_device.cpp
	src/fix_fft.cpp
	src/hmi.cpp
	src/monitor.cpp
	src/relay.cpp
	src/settings_store.cpp
	src/fonts/font7spp.cpp
	src/fonts/font8.cpp
	src/fonts/font16.cpp
	src/fonts/font20.cpp
	src/fonts/font24.cpp
	src/fonts/font_ub.cpp
	src/fonts/font_ubb.cpp
	src/fonts/font_ar.cpp
	src/fonts/font_gr.cpp
	src/fonts/font_sym32.cpp
	src/fonts/font_sym16.cpp
)

# Keep the compiler from replacing the delay line loops, which run every 64us, by
# calls to memmove() in slow flash memory
set_source_files_properties(src/time_engine.cpp PROPERTIES
	COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")

target_include_directories(uSDR-Pico PRIVATE inc)
target_compile_options(uSDR-Pico PRIVATE -Wall)
pico_set_program_name(uSDR-Pico "uSDR-Pico")
pico_set_program_version(uSDR-Pico "4.0")

# Pull in our pico_stdlib which aggregates commonly used features
target_link_libraries(uSDR-Pico pico_stdlib)

# Disable uart output, enable usb output
pico_enable_stdio_uart(uSDR-Pico 0)
pico_enable_stdio_usb(uSDR-Pico 1)

# Add any user requested libraries
target_link_libraries(uSDR-Pico
        pico_stdlib
		pico_multicore
		pico_flash
		hardware_flash
		hardware_i2c
		hardware_spi
		hardware_pwm
        hardware_gpio
        hardware_timer
        hardware_clocks
		hardware_pll
		hardware_adc
		hardware_dma
        )
		
# create map/bin/hex/uf2 file in addition to ELF.
pico_add_extra_outputs(uSDR-Pico)

