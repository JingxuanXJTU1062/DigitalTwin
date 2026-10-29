#include "sensor.h"
#include "main.h"
#include "config.h"
#include "fifo_integrity.h"
#include "transport.h"
#include <string.h>
#define FIFO_SPI_PRESCALER (APP_SPI_FIFO_DIVIDER == 32U ? SPI_BAUDRATEPRESCALER_32 : SPI_BAUDRATEPRESCALER_16)
_Static_assert(APP_SPI_FIFO_CHUNK > 0 && APP_SPI_FIFO_CHUNK <= APP_FIFO_BLOCK,
               "Invalid FIFO transaction size");
static uint8_t tx[1 + 7 * APP_SPI_FIFO_CHUNK], rx[1 + 7 * APP_SPI_FIFO_CHUNK];
static volatile int spi_done;
uint8_t sensor_whoami, sensor_registers[16];
uint8_t sensor_extra[4];
volatile uint8_t sensor_whoami_reads[16];
volatile uint32_t sensor_whoami_ok_count, sensor_whoami_io_errors;
volatile uint8_t sensor_whoami_fast;
volatile sensor_probe_diag_t sensor_probe_diag;
static uint8_t probe_capture_enabled;
volatile uint16_t sensor_fifo_status_raw;
volatile uint32_t sensor_fifo_invalid_status_count;
volatile uint16_t sensor_fifo_last_invalid_status;
volatile uint32_t sensor_spi_register_hz, sensor_spi_fifo_hz;
volatile uint32_t sensor_spi_transfer_errors, sensor_spi_last_hal_error;
volatile uint32_t sensor_fifo_last_chunks_completed;
volatile uint32_t sensor_fifo_max_read_ms;
volatile uint32_t sensor_spi_dma_enabled = APP_SPI_USE_DMA;
volatile uint32_t sensor_config_failed_check;
volatile uint32_t sensor_config_actual[11], sensor_config_expected[11];
/* Checks: 1 FS, 2 ODR, 3 watermark, 4 BDU, 5 increment,
 * 6 timestamp, 7 axes, 8 filter, 9 FIFO mode, 10 batching, 11 TS batching. */
static int config_check(unsigned index, uint32_t actual, uint32_t expected) {
  sensor_config_actual[index-1U] = actual;
  sensor_config_expected[index-1U] = expected;
  if (actual == expected) return 0;
  sensor_config_failed_check = index;
  return -4;
}
#define CHECK_CONFIG(i,a,e) do { if (config_check(i,a,e)) return -4; } while (0)
/* Minimum 72 NOPs plus loop overhead: >1 us at this project's 72 MHz.
 * Interrupts stay enabled. Applied to CS edges/BR switches, not each byte. */
static void spi_guard_delay(void) {
  for (volatile uint32_t i=0; i<72U; ++i) { __NOP(); }
}
static int spi_prepare(uint32_t prescaler) {
  if (hspi1.State != HAL_SPI_STATE_READY ||
      __HAL_SPI_GET_FLAG(&hspi1, SPI_FLAG_BSY) != RESET) return -1;
  /* CS is high. Change BR only while disabled and idle; avoid HAL reinit
   * and DMA/GPIO reconfiguration on every register/FIFO transition. */
  if ((hspi1.Instance->CR1 & SPI_CR1_BR) != prescaler) {
    __HAL_SPI_DISABLE(&hspi1);
    MODIFY_REG(hspi1.Instance->CR1, SPI_CR1_BR, prescaler);
  }
  __HAL_SPI_ENABLE(&hspi1);
  spi_guard_delay(); /* Establish mode-3 idle before asserting CS. */
  return 0;
}
/* Official driver calls are synchronous. Bulk transfers use DMA underneath;
 * bounded foreground wait leaves all interrupts and UART DMA running. */
static int32_t transfer_at(uint8_t reg, const uint8_t *src, uint8_t *dst,
                           uint16_t n, uint32_t prescaler) {
  if (n > sizeof(tx)-1U || n == 0U) return -1;
  tx[0] = reg;
  if (src) memcpy(tx+1, src, n); else memset(tx+1, 0xff, n);
  if (spi_prepare(prescaler) != 0) {
    sensor_spi_transfer_errors++;
    sensor_spi_last_hal_error = HAL_SPI_ERROR_FLAG;
    return -1;
  }
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
  spi_guard_delay(); /* CS-to-first-clock setup, including first access. */
  uint32_t selected_odr = 0;
  const uint8_t capture_probe = probe_capture_enabled && n == 1U &&
                               reg == (IIS3DWB_WHO_AM_I | 0x80U);
  if (capture_probe) {
    selected_odr = GPIOA->ODR;
    /* A failed transfer must not leave an old response in the snapshot. */
    rx[0] = rx[1] = 0;
  }
  HAL_StatusTypeDef status;
  if (n < 16U || !APP_SPI_USE_DMA) {
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, n+1U, 3);
  } else {
    spi_done = 0;
    status = HAL_SPI_TransmitReceive_DMA(&hspi1, tx, rx, n+1U);
    uint32_t start = HAL_GetTick();
    if (status == HAL_OK) {
      while (spi_done == 0 && (uint32_t)(HAL_GetTick()-start) < 3U) { __NOP(); }
      if (spi_done != 1) status = HAL_ERROR;
    }
  }
  uint32_t probe_hal_error = capture_probe ? hspi1.ErrorCode : 0;
  uint32_t probe_spi_sr = capture_probe ? hspi1.Instance->SR : 0;
  if (status != HAL_OK) {
    sensor_spi_transfer_errors++;
    sensor_spi_last_hal_error = hspi1.ErrorCode;
    (void)HAL_SPI_Abort(&hspi1); /* Also clean polling timeout state/DR. */
  }
  spi_guard_delay(); /* Final-clock-to-CS hold; HAL already waits for BSY. */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
  spi_guard_delay(); /* Minimum inactive interval before another access. */
  if (capture_probe) {
    sensor_probe_diag.hal_status = (uint32_t)status;
    sensor_probe_diag.hal_error = probe_hal_error;
    sensor_probe_diag.command = tx[0];
    sensor_probe_diag.dummy = tx[1];
    sensor_probe_diag.rx_command = rx[0];
    sensor_probe_diag.rx_value = rx[1];
    sensor_probe_diag.spi_cr1 = hspi1.Instance->CR1;
    sensor_probe_diag.spi_sr = probe_spi_sr;
    sensor_probe_diag.afio_mapr = AFIO->MAPR;
    sensor_probe_diag.gpioa_crl = GPIOA->CRL;
    sensor_probe_diag.gpioa_idr = GPIOA->IDR;
    sensor_probe_diag.gpioa_odr_selected = selected_odr;
    sensor_probe_diag.gpioa_odr_idle = GPIOA->ODR;
    sensor_probe_diag.captured++;
  }
  if (status != HAL_OK) return -1;
  if (dst) memcpy(dst, rx+1, n);
  return 0;
}
static int32_t transfer(uint8_t reg, const uint8_t *src, uint8_t *dst, uint16_t n) {
  return transfer_at(reg,src,dst,n,n < 16U ? SPI_BAUDRATEPRESCALER_128 : FIFO_SPI_PRESCALER);
}
static int32_t read_reg(void *h, uint8_t reg, uint8_t *p, uint16_t n) {
  (void)h; return transfer(reg | 0x80U, NULL, p, n);
}
static int32_t write_reg(void *h, uint8_t reg, const uint8_t *p, uint16_t n) {
  (void)h; return transfer(reg & 0x7fU, p, NULL, n);
}
stmdev_ctx_t sensor_ctx = {.write_reg=write_reg, .read_reg=read_reg, .mdelay=HAL_Delay};
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { if (h == &hspi1) spi_done = 1; }
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h) { if (h == &hspi1) spi_done = -1; }
#define TRY(x) do { if ((x) != 0) return -1; } while (0)
int sensor_init(void) {
  sensor_spi_register_hz = HAL_RCC_GetPCLK2Freq()/128U;
  sensor_spi_fifo_hz = HAL_RCC_GetPCLK2Freq()/APP_SPI_FIFO_DIVIDER;
  sensor_config_failed_check = 0;
  for (unsigned i=0; i<11; ++i) {
    sensor_config_actual[i] = UINT32_MAX;
    sensor_config_expected[i] = UINT32_MAX;
  }
  HAL_Delay(20);
  /* Probe at 72 MHz / 128 = 562.5 kHz before enabling acquisition.
   * Keep every result visible to the debugger; one lucky ID is insufficient. */
  sensor_whoami_ok_count = 0;
  sensor_whoami_io_errors = 0;
  sensor_whoami_fast = 0;
  sensor_probe_diag = (sensor_probe_diag_t){0};
  probe_capture_enabled = 1;
  for (unsigned i = 0; i < 16; ++i) {
    uint8_t id = 0;
    int32_t rc = iis3dwb_device_id_get(&sensor_ctx, &id);
    sensor_whoami_reads[i] = id;
    sensor_whoami = id;
    if (rc != 0) ++sensor_whoami_io_errors;
    else if (id == IIS3DWB_ID) ++sensor_whoami_ok_count;
    HAL_Delay(2);
  }
  probe_capture_enabled = 0;
  if (sensor_whoami_io_errors) return -1;
  if (sensor_whoami_ok_count != 16U) return -2;
  TRY(iis3dwb_reset_set(&sensor_ctx, 1));
  uint8_t rst = 1; uint32_t start = HAL_GetTick();
  do {
    TRY(iis3dwb_reset_get(&sensor_ctx, &rst));
    if ((uint32_t)(HAL_GetTick()-start) > 100U) return -3;
  } while (rst);
  TRY(iis3dwb_auto_increment_set(&sensor_ctx, 1));
  TRY(iis3dwb_block_data_update_set(&sensor_ctx, 1));
  TRY(iis3dwb_i2c_interface_set(&sensor_ctx, IIS3DWB_I2C_DISABLE));
  TRY(iis3dwb_spi_mode_set(&sensor_ctx, IIS3DWB_SPI_4_WIRE));
  TRY(iis3dwb_xl_axis_selection_set(&sensor_ctx, IIS3DWB_ENABLE_ALL));
  TRY(iis3dwb_xl_full_scale_set(&sensor_ctx, APP_FS_ENUM));
  TRY(iis3dwb_xl_filt_path_on_out_set(&sensor_ctx, IIS3DWB_LP_6k3Hz));
  TRY(iis3dwb_usr_offset_block_set(&sensor_ctx, 0));
  TRY(iis3dwb_fifo_mode_set(&sensor_ctx, IIS3DWB_BYPASS_MODE));
  TRY(iis3dwb_fifo_watermark_set(&sensor_ctx, APP_WATERMARK));
  TRY(iis3dwb_fifo_stop_on_wtm_set(&sensor_ctx, 0));
  TRY(iis3dwb_fifo_temp_batch_set(&sensor_ctx, IIS3DWB_TEMP_NOT_BATCHED));
  TRY(iis3dwb_fifo_timestamp_batch_set(&sensor_ctx, IIS3DWB_DEC_32));
  TRY(iis3dwb_timestamp_set(&sensor_ctx, 1));
  TRY(iis3dwb_pin_mode_set(&sensor_ctx, IIS3DWB_PUSH_PULL));
  TRY(iis3dwb_pin_polarity_set(&sensor_ctx, IIS3DWB_ACTIVE_HIGH));
  iis3dwb_pin_int_route_t route = {0}; route.fifo_th=1; route.fifo_ovr=1;
  TRY(iis3dwb_pin_int1_route_set(&sensor_ctx, &route));
  TRY(iis3dwb_xl_data_rate_set(&sensor_ctx, IIS3DWB_XL_ODR_26k7Hz));
  HAL_Delay(20); /* Discard start-up/filter settling output while FIFO bypassed. */
  /* Read back critical settings before acquiring. */
  iis3dwb_fs_xl_t fs; iis3dwb_odr_xl_t odr; uint16_t watermark;
  TRY(iis3dwb_xl_full_scale_get(&sensor_ctx, &fs));
  TRY(iis3dwb_xl_data_rate_get(&sensor_ctx, &odr));
  TRY(iis3dwb_fifo_watermark_get(&sensor_ctx, &watermark));
  CHECK_CONFIG(1, fs, APP_FS_ENUM);
  CHECK_CONFIG(2, odr, IIS3DWB_XL_ODR_26k7Hz);
  CHECK_CONFIG(3, watermark, APP_WATERMARK);
  uint8_t bdu, increment, timestamp;
  iis3dwb_xl_axis_sel_t axes;
  iis3dwb_filt_xl_en_t filter;
  TRY(iis3dwb_block_data_update_get(&sensor_ctx,&bdu));
  TRY(iis3dwb_auto_increment_get(&sensor_ctx,&increment));
  TRY(iis3dwb_timestamp_get(&sensor_ctx,&timestamp));
  TRY(iis3dwb_xl_axis_selection_get(&sensor_ctx,&axes));
  TRY(iis3dwb_xl_filt_path_on_out_get(&sensor_ctx,&filter));
  CHECK_CONFIG(4, bdu, 1);
  CHECK_CONFIG(5, increment, 1);
  CHECK_CONFIG(6, timestamp, 1);
  CHECK_CONFIG(7, axes, IIS3DWB_ENABLE_ALL);
  CHECK_CONFIG(8, filter, IIS3DWB_LP_6k3Hz);
  return 0;
}
int sensor_restart_fifo(void) {
  TRY(iis3dwb_fifo_mode_set(&sensor_ctx, IIS3DWB_BYPASS_MODE));
  iis3dwb_fifo_mode_t mode;
  TRY(iis3dwb_fifo_mode_get(&sensor_ctx, &mode));
  if (mode != IIS3DWB_BYPASS_MODE) return -4;
  TRY(iis3dwb_fifo_xl_batch_set(&sensor_ctx, IIS3DWB_XL_BATCHED_AT_26k7Hz));
  uint8_t ctrl3;
  TRY(iis3dwb_read_reg(&sensor_ctx, IIS3DWB_FIFO_CTRL3, &ctrl3, 1));
  if ((ctrl3 & 0x0fU) != IIS3DWB_XL_BATCHED_AT_26k7Hz) return -4;
  TRY(iis3dwb_fifo_mode_set(&sensor_ctx, IIS3DWB_STREAM_MODE));
  TRY(iis3dwb_fifo_mode_get(&sensor_ctx, &mode));
  if (mode != IIS3DWB_STREAM_MODE) return -4;
  return 0; /* Timestamp counter deliberately not reset on gap. */
}
int sensor_start(void) {
  /* Check identity at the selected FIFO clock before starting acquisition. */
  TRY(transfer_at(IIS3DWB_WHO_AM_I|0x80U,NULL,&sensor_whoami,1,FIFO_SPI_PRESCALER));
  sensor_whoami_fast = sensor_whoami;
  if (sensor_whoami_fast != IIS3DWB_ID) return -6;
  TRY(iis3dwb_timestamp_rst(&sensor_ctx));
  TRY(sensor_restart_fifo());
  /* Snapshot 07h..16h includes FIFO, interrupt and primary control registers. */
  TRY(iis3dwb_read_reg(&sensor_ctx, 0x07, sensor_registers, sizeof(sensor_registers)));
  const uint8_t addr[4]={0x63,0x17,0x19,0x18};
  for (unsigned i=0;i<4;i++) TRY(iis3dwb_read_reg(&sensor_ctx,addr[i],sensor_extra+i,1));
  iis3dwb_fifo_mode_t mode; iis3dwb_bdr_xl_t bdr;
  iis3dwb_fifo_timestamp_batch_t ts;
  TRY(iis3dwb_fifo_mode_get(&sensor_ctx,&mode));
  /* Upstream getter tests 0x10 for a four-bit field whose enum is 10
   * (0x0a), so valid batching is incorrectly reported as disabled.
   * Read through the official register API and compare the exact field;
   * preserve unrecognized values so configuration checks fail closed. */
  uint8_t fifo_ctrl3;
  TRY(iis3dwb_read_reg(&sensor_ctx, IIS3DWB_FIFO_CTRL3, &fifo_ctrl3, 1));
  bdr = (iis3dwb_bdr_xl_t)(fifo_ctrl3 & 0x0fU);
  TRY(iis3dwb_fifo_timestamp_batch_get(&sensor_ctx,&ts));
  CHECK_CONFIG(9, mode, IIS3DWB_STREAM_MODE);
  CHECK_CONFIG(10, bdr, IIS3DWB_XL_BATCHED_AT_26k7Hz);
  CHECK_CONFIG(11, ts, IIS3DWB_DEC_32);
  return 0;
}
int sensor_read_xyz(int16_t xyz[3]) { return (int)iis3dwb_acceleration_raw_get(&sensor_ctx, xyz); }
int sensor_read_fifo_block(iis3dwb_fifo_out_raw_t *out) {
  /* FIFO pops on read; each new transaction restarts at TAG (78h).
   * Keep exact FIFO order and 128-entry protocol frames, but bound each
   * SPI transaction to 16 complete entries (113 bytes with address).
   * Never retry a failed chunk: some entries may already have been popped. */
  sensor_fifo_last_chunks_completed=0;
  uint32_t start=HAL_GetTick();
  for (unsigned offset=0; offset<APP_FIFO_BLOCK; offset+=APP_SPI_FIFO_CHUNK) {
    unsigned count=APP_FIFO_BLOCK-offset;
    if (count > APP_SPI_FIFO_CHUNK) count=APP_SPI_FIFO_CHUNK;
    if (iis3dwb_fifo_out_multi_raw_get(&sensor_ctx,out+offset,(uint16_t)count)!=0)
      return -1;
    sensor_fifo_last_chunks_completed++;
    /* UART DMA completion only publishes a flag. Service it between chunks
     * so queued frames need not wait for the whole FIFO block to finish.
     * Called in foreground, after CS is released and SPI is idle. */
    transport_poll();
  }
  uint32_t elapsed=HAL_GetTick()-start;
  if (elapsed > sensor_fifo_max_read_ms) sensor_fifo_max_read_ms=elapsed;
  return 0;
}
int sensor_fifo_status(iis3dwb_fifo_status_t *status) {
  /* Upstream dbaee0f fifo_status_get uses 0x3f (6 bits). DS12569 defines
   * DIFF_FIFO[9:0]. Read both status bytes atomically; preserve latched overrun.
   * Official source stays unmodified; see docs/DEPENDENCIES.md. */
  uint8_t raw[2];
  if (iis3dwb_read_reg(&sensor_ctx,IIS3DWB_FIFO_STATUS1,raw,2)!=0) return -1;
  sensor_fifo_status_raw = (uint16_t)(raw[0] | ((uint16_t)raw[1] << 8));
  /* STATUS2 bit 2 is fixed zero. Never treat a malformed reply as valid
   * level/overrun data. Caller marks a SPI gap and recovers the FIFO. Do not
   * retry silently: reading STATUS2 may already have cleared latched flags. */
  if (!FIFO_STATUS_RESERVED_OK(sensor_fifo_status_raw)) {
    sensor_fifo_invalid_status_count++;
    sensor_fifo_last_invalid_status = sensor_fifo_status_raw;
    return -2;
  }
  status->fifo_level=(uint16_t)(raw[0]|((uint16_t)(raw[1]&3U)<<8));
  status->fifo_ovr=((raw[1]&0x48U)!=0U);
  status->fifo_full=((raw[1]&0x20U)!=0U);
  status->fifo_th=((raw[1]&0x80U)!=0U);
  status->fifo_bdr=((raw[1]&0x10U)!=0U);
  return 0;
}
