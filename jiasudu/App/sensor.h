#ifndef SENSOR_H
#define SENSOR_H
#include "iis3dwb_reg.h"
extern stmdev_ctx_t sensor_ctx;
extern uint8_t sensor_whoami;
extern volatile uint8_t sensor_whoami_reads[16];
extern volatile uint32_t sensor_whoami_ok_count, sensor_whoami_io_errors;
extern volatile uint8_t sensor_whoami_fast;
/* Last startup WHO_AM_I transaction. Register snapshots are not waveforms. */
typedef struct {
  uint32_t captured, hal_status, hal_error;
  uint32_t spi_cr1, spi_sr, afio_mapr, gpioa_crl;
  uint32_t gpioa_idr, gpioa_odr_selected, gpioa_odr_idle;
  uint8_t command, dummy, rx_command, rx_value;
} sensor_probe_diag_t;
extern volatile sensor_probe_diag_t sensor_probe_diag;
extern volatile uint16_t sensor_fifo_status_raw;
extern volatile uint32_t sensor_fifo_invalid_status_count;
extern volatile uint16_t sensor_fifo_last_invalid_status;
extern volatile uint32_t sensor_spi_register_hz, sensor_spi_fifo_hz;
extern volatile uint32_t sensor_spi_transfer_errors, sensor_spi_last_hal_error;
extern volatile uint32_t sensor_fifo_last_chunks_completed;
extern volatile uint32_t sensor_fifo_max_read_ms, sensor_spi_dma_enabled;
extern volatile uint32_t sensor_config_failed_check;
extern volatile uint32_t sensor_config_actual[11], sensor_config_expected[11];
extern uint8_t sensor_registers[16];
extern uint8_t sensor_extra[4]; /* 63h, 17h, 19h, 18h readback. */
int sensor_init(void);
int sensor_start(void);
int sensor_restart_fifo(void);
int sensor_read_xyz(int16_t xyz[3]); /* Debug snapshot only, not continuous stream. */
int sensor_fifo_status(iis3dwb_fifo_status_t *status);
int sensor_read_fifo_block(iis3dwb_fifo_out_raw_t *out);
#endif
