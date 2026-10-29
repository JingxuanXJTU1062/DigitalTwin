#include "main.h"
#include "sensor.h"
#include "acquisition.h"
int main(void) {
  board_init();
  int result=sensor_init();
  if (!result) result=sensor_start();
  acquisition_init(result);
  for (;;) {
    acquisition_poll();
    /* No printf, delay, dynamic allocation, or analysis in acquisition path. */
  }
}
