#include <stdint.h>
void X_V5_Stop_Now(uint8_t addr, uint8_t sync);
void X_V5_En_Control(uint8_t addr, uint8_t state, uint8_t sync);
void X_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t acc, uint16_t speed, uint8_t sync);
