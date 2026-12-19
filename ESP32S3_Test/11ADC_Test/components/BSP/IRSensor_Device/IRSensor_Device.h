#ifndef __IR_SENSOR_DEVICE_H__
#define __IR_SENSOR_DEVICE_H__

#include "esp_err.h"

esp_err_t IRSensor_Device_Init(void);
esp_err_t IRSensor_Device_Read(uint16_t *value);

#endif