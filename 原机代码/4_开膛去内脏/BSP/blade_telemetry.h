#ifndef BLADE_TELEMETRY_H
#define BLADE_TELEMETRY_H

#include <stdint.h>

typedef struct {
    uint32_t query_count;
    uint32_t reply_count;
    int16_t rpm_x10;
    uint16_t age_ms;
    uint8_t valid;
} GuttingDriveFeedback;

/* Keil Watch: indices 0, 1, 2 correspond to drive addresses 1, 2, 3. */
extern volatile GuttingDriveFeedback g_gutting_drive[3];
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
