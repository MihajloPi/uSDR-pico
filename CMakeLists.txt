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
# usdr.c	main loop and initialisation of the software
# lcd.c		LCD driver stuff; pay attention, X different HW implementations exist
# si5351.c	The drivers for setting output frequency and phase in the SI5351 chip
# dsp.c		The signal processing stuff, either timedomain or frequency domain
#		(it #includes dsp_tim.inc or dsp_fft.inc, so do not add those to the list below)
# fix_fft.c	The FFT transformations in fixed point format
# hmi.c		All user interaction, controlling freq, modulation, levels, etc
# monitor.c	A tty shell on a serial interface
# relay.c	Switching for the band filter and attenuator relays
# font*.c	Graphical character fonts
add_executable(uSDR-Pico 
	src/usdr.c
	src/lcd.c
	src/si5351.c
	src/dsp.c
	src/fix_fft.c
	src/hmi.c
	src/monitor.c
	src/relay.c
	src/fonts/font7spp.c
	src/fonts/font8.c
	src/fonts/font16.c
	src/fonts/font20.c
	src/fonts/font24.c
	src/fonts/font_ub.c
	src/fonts/font_ubb.c
	src/fonts/font_ar.c
	src/fonts/font_gr.c
	src/fonts/font_sym32.c
	src/fonts/font_sym16.c
)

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

