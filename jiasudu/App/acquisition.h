#ifndef ACQUISITION_H
#define ACQUISITION_H
void acquisition_init(int sensor_status);
void acquisition_poll(void);
void acquisition_irq(void);
#endif
