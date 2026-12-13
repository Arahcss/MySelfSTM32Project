#ifndef __MPU6050_DEVICE__
#define __MPU6050_DEVICE__

#include <stdint.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/i2c_master.h"

#define MPU6050_I2C_SDA_PIN         GPIO_NUM_4
#define MPU6050_I2C_SCL_PIN         GPIO_NUM_5
#define MPU6050_I2C_FREQ_HZ         400000
#define MPU6050_I2C_ADDR            0x68

#define MPU6050_REG_SMPLRT_DIV      0x19
#define MPU6050_REG_CONFIG          0x1A
#define MPU6050_REG_GYRO_CONFIG     0x1B
#define MPU6050_REG_ACCEL_CONFIG    0x1C
#define MPU6050_REG_ACCEL_XOUT_H    0x3B
#define MPU6050_REG_PWR_MGMT_1      0x6B
#define MPU6050_REG_WHO_AM_I        0x75
#define MPU6050_WHO_AM_I_VAL        0x68

/* ±2g 量程：16384 LSB/g  ±250°/s 量程：131 LSB/°/s */
#define MPU6050_ACCEL_LSB_PER_G     16384.0f
#define MPU6050_GYRO_LSB_PER_DPS    131.0f
#define MPU6050_TEMP_SENSITIVITY    340.0f
#define MPU6050_TEMP_OFFSET         36.53f

typedef struct
{
    float accel_x, accel_y, accel_z;    /* 单位: g */
    float gyro_x,  gyro_y,  gyro_z;     /* 单位: °/s */
    float temp;                         /* 单位: ℃ */
} MPU6050_Data_t;

esp_err_t MPU6050_Init(void);
esp_err_t MPU6050_ReadData(MPU6050_Data_t *data);

#endif
