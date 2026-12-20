#ifndef __IR_SENSOR_DEVICE_H__
#define __IR_SENSOR_DEVICE_H__

#include <stdint.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#define IRSENSOR_ADC_UNIT           ADC_UNIT_1
#define IRSENSOR_ADC_CHANNEL        ADC_CHANNEL_0          /* ESP32-S3: CH0 = GPIO1 */
#define IRSENSOR_ADC_GPIO_PIN       GPIO_NUM_1
#define IRSENSOR_ADC_ATTEN          ADC_ATTEN_DB_12        /* 量程约 0~3.1V */
#define IRSENSOR_ADC_BITWIDTH       ADC_BITWIDTH_12
#define IRSENSOR_ADC_SAMPLE_NUM     8                      /* 单次读取的采样次数（取平均） */

esp_err_t IRSensor_Device_Init(void);
esp_err_t IRSensor_Device_Read(uint16_t *value);            /* 原始码值 0~4095 */
esp_err_t IRSensor_Device_ReadVoltage(uint16_t *mv);        /* 校准后电压，单位 mV */

#endif
