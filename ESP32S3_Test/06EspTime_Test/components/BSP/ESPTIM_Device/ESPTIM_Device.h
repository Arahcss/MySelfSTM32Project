#ifndef __ESPTIM_DEVICE_H__
#define __ESPTIM_DEVICE_H__

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "RGB_Device.h"
#include "esp_timer.h"

void esptim_init(uint64_t tps);
void esptim_callback(void *arg);

#endif