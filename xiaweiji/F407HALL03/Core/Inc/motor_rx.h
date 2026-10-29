#ifndef MOTOR_RX_H
#define MOTOR_RX_H
#include <stdint.h>
void MotorRx_Init(void);
void MotorRx_IRQHandler(void);
void MotorRx_Process(void);
void MotorRx_SendIfDue(void);
#endif
