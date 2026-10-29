#ifndef MOTOR_TELEMETRY_H
#define MOTOR_TELEMETRY_H
#include <stdint.h>
void MotorTelemetry_Init(void);
uint32_t MotorTelemetry_Millis(void);
void MotorTelemetry_ProcessRx(void);
void MotorTelemetry_ControlSent(void);
uint8_t MotorTelemetry_BusReady(void);
void MotorTelemetry_Task(uint8_t flags, uint8_t allow_query);
#endif
