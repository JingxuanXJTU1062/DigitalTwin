#ifndef BLADE_TELEMETRY_H
#define BLADE_TELEMETRY_H

#include <stdint.h>

extern volatile uint32_t g_blade_query_count;
extern volatile uint32_t g_blade_rx_byte_count;
extern volatile uint32_t g_blade_rx_error_count;
extern volatile uint32_t g_blade_reply_count;
extern volatile int16_t g_blade_rpm_x10;
extern volatile uint8_t g_blade_valid;

void BladeTelemetry_Init(void);
void BladeTelemetry_OpenIdleWindow(void);
void BladeTelemetry_ServiceIdle(void);
void BladeTelemetry_CloseIdleWindow(void);
void BladeTelemetry_DriveUartIRQ(void);

#endif
