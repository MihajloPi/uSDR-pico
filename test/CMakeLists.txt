# Tests that run on a Linux PC, without a Pico or the Pico SDK:
#
#     cmake -S test -B build/test
#     cmake --build build/test --parallel
#     ctest --test-dir build/test --output-on-failure
#
cmake_minimum_required(VERSION 3.20)
project(uSDR-Pico-test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(GLOB SOURCES CONFIGURE_DEPENDS ${ROOT}/src/*.cpp ${ROOT}/src/fonts/*.cpp)
file(GLOB HEADERS CONFIGURE_DEPENDS ${ROOT}/inc/*.h)
list(FILTER SOURCES EXCLUDE REGEX "/main\\.cpp$")

# Replace the headers of the Pico SDK
set(SDK_DIR ${CMAKE_BINARY_DIR}/sdk)
foreach(header hardware/flash pico pico/bootrom pico/flash
        pico/multicore pico/sem pico/stdlib
        pico/time pico/types hardware/adc hardware/dma hardware/gpio hardware/i2c
        hardware/irq hardware/pwm hardware/spi hardware/structs/bus_ctrl hardware/timer)
  file(CONFIGURE OUTPUT ${SDK_DIR}/${header}.h
       CONTENT "#include \"fake_sdk.h\"\n")
endforeach()

enable_testing()

# Test both DSP engines. The engine is a constant in usdr.h, so each gets its
# own copy of the headers.
foreach(engine fft time)
  if(engine STREQUAL "fft")
    set(use_fft true)
  else()
    set(use_fft false)
  endif()
  set(include_dir ${CMAKE_BINARY_DIR}/inc_${engine})
  foreach(header ${HEADERS})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${header})
    get_filename_component(name ${header} NAME)
    file(READ ${header} text)
    if(name STREQUAL "usdr.h")
      set(pattern "kUseFftEngine = (true|false);")
      if(NOT text MATCHES "${pattern}")
        message(FATAL_ERROR "kUseFftEngine not found in usdr.h")
      endif()
      string(REGEX REPLACE "${pattern}" "kUseFftEngine = ${use_fft};"
             text "${text}")
    endif()
    file(CONFIGURE OUTPUT ${include_dir}/${name} CONTENT "${text}" @ONLY)
  endforeach()

  set(lib firmware_${engine})
  add_library(${lib} STATIC ${SOURCES} simulator.cpp)
  target_include_directories(${lib} PUBLIC ${include_dir} ${SDK_DIR}
                             ${CMAKE_CURRENT_SOURCE_DIR})
  # The firmware puts addresses in 32 bit DMA registers, so static data must be
  # at a low address. On ARM, char is unsigned. Formats like %lu differ on a PC.
  target_compile_options(${lib} PUBLIC -Wall -Wno-format -funsigned-char
                         -fno-pie -fsanitize=undefined
                         -fno-sanitize-recover=undefined)
  target_link_options(${lib} PUBLIC -no-pie -fsanitize=undefined)

  # These tests have their own main()
  add_library(main_${engine} OBJECT ${ROOT}/src/main.cpp)
  target_compile_definitions(main_${engine} PRIVATE main=FirmwareMain)
  target_link_libraries(main_${engine} ${lib})

  foreach(test si5351 settings_store dsp firmware restore)
    set(target ${test}_test_${engine})
    add_executable(${target} ${test}_test.cpp)
    if(test MATCHES "firmware|restore")
      target_sources(${target} PRIVATE $<TARGET_OBJECTS:main_${engine}>)
    endif()
    target_link_libraries(${target} ${lib})
    if(test STREQUAL "restore")
      foreach(case RANGE 4)
        add_test(NAME ${target}_${case} COMMAND ${target} ${case})
      endforeach()
    else()
      add_test(NAME ${target} COMMAND ${target})
    endif()
  endforeach()
endforeach()
