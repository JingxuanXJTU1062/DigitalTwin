#include <assert.h>
#define main firmware_main
#include "../APP/main.c"
#undef main

static uint8_t commands, stop_commands, last_address;
static int8_t dc1, dc2;
static uint8_t bus_ready = 1;
void board_init(void) {} void Motor_Init(void) {} void TTP223_Init(void) {}
uint8_t TTP223_ReadState(void) { return 0; }
void MotorTelemetry_Init(void) {} uint32_t MotorTelemetry_Millis(void) { return 0; }
void MotorTelemetry_ProcessRx(void) {} void MotorTelemetry_ControlSent(void) {}
void MotorTelemetry_Task(uint8_t flags, uint8_t allow) { (void)flags; (void)allow; }
uint8_t MotorTelemetry_BusReady(void) { return bus_ready; }
void Motor1_SetSpeed(int8_t speed) { dc1 = speed; }
void Motor2_SetSpeed(int8_t speed) { dc2 = speed; }
void X_V5_Stop_Now(uint8_t addr, uint8_t sync) { (void)sync; ++stop_commands; last_address = addr; }
void X_V5_En_Control(uint8_t a, uint8_t b, uint8_t c) { (void)a; (void)b; (void)c; }
void X_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t acc, uint16_t speed, uint8_t sync)
{
    static const uint16_t speeds[] = {300,2000,10000,20000,2000};
    (void)acc; (void)sync;
    assert(addr >= 1 && addr <= 5 && speed == speeds[addr-1]);
    assert(dir == ((addr == 3 || addr == 5) ? 1 : 0));
    ++commands; last_address = addr;
}

int main(void)
{
    Descale_Update(1, 0); assert(commands == 1 && last_address == 1);
    Descale_Update(1, 199); assert(commands == 1);
    Descale_Update(1, 200); assert(commands == 2);
    /* Stop while waiting for a query reply: PWM off immediately, UART waits. */
    bus_ready = 0;
    Descale_Update(0, 201);
    assert(stop_commands == 0 && dc1 == 0 && dc2 == 0);
    bus_ready = 1;
    Descale_Update(0, 220); assert(stop_commands == 1 && last_address == 1);
    Descale_Update(0, 240); Descale_Update(0, 260); Descale_Update(0, 280); Descale_Update(0, 300);
    assert(stop_commands == 5 && last_address == 5);
    Descale_Update(0, 320); assert(s_state == DESCALE_STOPPED);
    Descale_Update(1, 400); Descale_Update(1, 600); Descale_Update(1, 800);
    Descale_Update(1, 1000); Descale_Update(1, 1200);
    assert(dc1 == 0 && dc2 == 0);
    Descale_Update(1, 1400); assert(dc1 == 20 && dc2 == 0);
    Descale_Update(1, 1409); assert(dc2 == 0);
    Descale_Update(1, 1410); assert(dc2 == -20 && s_state == DESCALE_RUNNING);
    return 0;
}
