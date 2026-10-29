#ifndef CONFIG_H
#define CONFIG_H
#include <stdint.h>
#ifndef APP_LOW_RATE
#define APP_LOW_RATE 0U
#endif
#ifndef APP_UART_BAUD
#define APP_UART_BAUD 3000000U
#endif
#ifndef APP_DIAGNOSTIC_NO_FIFO_TX
#define APP_DIAGNOSTIC_NO_FIFO_TX 0U
#endif
#define APP_FS_G 16U
#define APP_ODR_NUM 26667U
#define APP_ODR_DEN 1U
#define APP_WATERMARK 128U
#define APP_FIFO_BLOCK 128U
#define APP_SPI_FIFO_CHUNK 16U /* Independent CS/address transaction per chunk. */
#ifndef APP_SPI_FIFO_DIVIDER
#define APP_SPI_FIFO_DIVIDER 16U
#endif
#if APP_SPI_FIFO_DIVIDER != 16U && APP_SPI_FIFO_DIVIDER != 32U
#error Unsupported FIFO SPI divider
#endif
#ifndef APP_SPI_USE_DMA
#define APP_SPI_USE_DMA 0U /* Default polling profile; diagnostic build may override. */
#endif
#define APP_TS_DECIMATION 32U
#define APP_TS_TICK_NS 25000U
#define APP_QUEUE_SLOTS 8U
#define APP_CALIBRATION_ID 0U /* 0: nominal, NOT measured calibration. */
#define APP_BIAS_X 0.0f
#define APP_BIAS_Y 0.0f
#define APP_BIAS_Z 0.0f
#define APP_GAIN_X 1.0f
#define APP_GAIN_Y 1.0f
#define APP_GAIN_Z 1.0f
#if APP_FS_G == 2
#define APP_SENSITIVITY_UG 61U
#define APP_FS_ENUM IIS3DWB_2g
#elif APP_FS_G == 4
#define APP_SENSITIVITY_UG 122U
#define APP_FS_ENUM IIS3DWB_4g
#elif APP_FS_G == 8
#define APP_SENSITIVITY_UG 244U
#define APP_FS_ENUM IIS3DWB_8g
#elif APP_FS_G == 16
#define APP_SENSITIVITY_UG 488U
#define APP_FS_ENUM IIS3DWB_16g
#else
#error Unsupported full scale
#endif
#endif
