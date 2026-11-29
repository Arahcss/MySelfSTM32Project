#ifndef __EXIT_DEVICE__
#define __EXIT_DEVICE__

#include "driver/gpio.h"
#include "esp_system.h"
#include "RGB_Device.h"

#define BOOT_INT_GPIO_PIN   GPIO_NUM_0

void exit_init(void);

#endif
