#ifndef BLADE_TELEMETRY_H
#define BLADE_TELEMETRY_H

void BladeTelemetry_Init(void);
void BladeTelemetry_OpenIdleWindow(void);
void BladeTelemetry_CloseIdleWindow(void);
void BladeTelemetry_DriveUartIRQ(void);

#endif
