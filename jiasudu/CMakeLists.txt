cmake_minimum_required(VERSION 3.22)
project(iis3dwb_acquisition LANGUAGES C ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
option(APP_DIAGNOSTIC_NO_FIFO_TX "Acquire/check FIFO but transmit only metadata/status" OFF)
option(APP_DIAGNOSTIC_SPI_DMA "Use SPI DMA for FIFO comparison at the same clock" OFF)
option(APP_DIAGNOSTIC_SPI_SLOW "Use 2.25 MHz FIFO SPI for signal integrity comparison" OFF)
option(APP_LOW_RATE "Filtered 833.34375 Hz demo, SPI DMA 2.25MHz, UART 115200" OFF)
if(APP_LOW_RATE AND APP_DIAGNOSTIC_NO_FIFO_TX)
  message(FATAL_ERROR "Low-rate recording and acquisition-only diagnostic are separate modes")
endif()
set(HAL Drivers/STM32F1xx_HAL_Driver)
set(DEVICE Drivers/CMSIS/Device/ST/STM32F1xx)
set(HAL_MODULES hal hal_cortex hal_rcc hal_rcc_ex hal_gpio hal_gpio_ex hal_dma hal_flash hal_flash_ex hal_pwr hal_spi hal_uart)
foreach(module IN LISTS HAL_MODULES)
  list(APPEND HAL_SOURCES ${HAL}/Src/stm32f1xx_${module}.c)
endforeach()
# Content fingerprint changes when acquisition source or configuration changes.
file(GLOB_RECURSE APP_FILES CONFIGURE_DEPENDS App/*.c App/*.h Core/*.c Core/*.h)
set(FINGERPRINT_FILES ${APP_FILES} ${CMAKE_SOURCE_DIR}/acquisition.ioc
  ${CMAKE_SOURCE_DIR}/STM32F103C8TX_FLASH.ld
  ${CMAKE_SOURCE_DIR}/Drivers/IIS3DWB/iis3dwb_reg.c
  ${CMAKE_SOURCE_DIR}/Drivers/IIS3DWB/iis3dwb_reg.h)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FINGERPRINT_FILES})
set(BUILD_CONTENT "")
string(APPEND BUILD_CONTENT "diagnostic_no_fifo_tx=${APP_DIAGNOSTIC_NO_FIFO_TX};")
string(APPEND BUILD_CONTENT "diagnostic_spi_dma=${APP_DIAGNOSTIC_SPI_DMA};")
string(APPEND BUILD_CONTENT "diagnostic_spi_slow=${APP_DIAGNOSTIC_SPI_SLOW};")
string(APPEND BUILD_CONTENT "low_rate=${APP_LOW_RATE};")
foreach(file IN LISTS FINGERPRINT_FILES)
  file(SHA256 "${file}" HASH)
  string(APPEND BUILD_CONTENT "${HASH}")
endforeach()
string(SHA256 BUILD_HASH "${BUILD_CONTENT}")
string(SUBSTRING "${BUILD_HASH}" 0 32 BUILD_ID)
add_executable(acquisition.elf ${APP_FILES} ${HAL_SOURCES}
  Drivers/IIS3DWB/iis3dwb_reg.c
  ${DEVICE}/Source/Templates/system_stm32f1xx.c
  ${DEVICE}/Source/Templates/gcc/startup_stm32f103xb.s)
target_include_directories(acquisition.elf PRIVATE Core/Inc App Drivers/IIS3DWB
  ${HAL}/Inc Drivers/CMSIS/Include ${DEVICE}/Include)
target_compile_definitions(acquisition.elf PRIVATE USE_HAL_DRIVER STM32F103xB
  APP_BUILD_ID="${BUILD_ID}")
if(APP_DIAGNOSTIC_NO_FIFO_TX)
  target_compile_definitions(acquisition.elf PRIVATE APP_DIAGNOSTIC_NO_FIFO_TX=1)
endif()
if(APP_DIAGNOSTIC_SPI_DMA)
  target_compile_definitions(acquisition.elf PRIVATE APP_SPI_USE_DMA=1)
endif()
if(APP_LOW_RATE)
  target_compile_definitions(acquisition.elf PRIVATE APP_LOW_RATE=1 APP_SPI_USE_DMA=1 APP_SPI_FIFO_DIVIDER=32 APP_UART_BAUD=115200)
endif()
if(APP_DIAGNOSTIC_SPI_SLOW)
  target_compile_definitions(acquisition.elf PRIVATE APP_SPI_FIFO_DIVIDER=32)
endif()
target_compile_options(acquisition.elf PRIVATE -mcpu=cortex-m3 -mthumb -Os -g3
  -ffunction-sections -fdata-sections -fno-common -Wall -Wextra -Werror)
target_link_options(acquisition.elf PRIVATE -mcpu=cortex-m3 -mthumb
  -nostartfiles -T${CMAKE_SOURCE_DIR}/STM32F103C8TX_FLASH.ld --specs=nano.specs --specs=nosys.specs
  -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/acquisition.map,--print-memory-usage)
set_property(TARGET acquisition.elf APPEND PROPERTY LINK_DEPENDS ${CMAKE_SOURCE_DIR}/STM32F103C8TX_FLASH.ld)
add_custom_command(TARGET acquisition.elf POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:acquisition.elf> ${CMAKE_BINARY_DIR}/acquisition.hex
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:acquisition.elf> ${CMAKE_BINARY_DIR}/acquisition.bin
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:acquisition.elf>)
file(WRITE ${CMAKE_BINARY_DIR}/build_id.txt "${BUILD_ID}\n")
