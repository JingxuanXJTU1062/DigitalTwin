#ifndef HOST_HAL_H
#define HOST_HAL_H
#include <stdint.h>
uint32_t HAL_GetTick(void);
#define __get_PRIMASK() 0U
#define __disable_irq() ((void)0)
#define __set_PRIMASK(value) ((void)(value))
#endif
