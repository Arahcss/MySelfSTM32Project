#include "MPU6050_Device.h"

static const char *TAG = "mpu6050";

static i2c_master_bus_handle_t s_bus_handle = NULL;
static i2c_master_dev_handle_t s_dev_handle = NULL;

static esp_err_t MPU6050_WriteReg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};

    return i2c_master_transmit(s_dev_handle, buf, sizeof(buf), 100);
}

static esp_err_t MPU6050_ReadRegs(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_dev_handle, &reg, 1, buf, len, 100);
}

esp_err_t MPU6050_Init(void)
{
    esp_err_t ret;
    uint8_t who_am_i = 0;

    i2c_master_bus_config_t bus_config = {
        .i2c_port           = -1,
        .sda_io_num         = MPU6050_I2C_SDA_PIN,
        .scl_io_num         = MPU6050_I2C_SCL_PIN,
        .clk_source         = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt  = 7,
        .intr_priority      = 0,
        .trans_queue_depth  = 0,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &s_bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = MPU6050_I2C_ADDR,
        .scl_speed_hz    = MPU6050_I2C_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus_handle, &dev_config, &s_dev_handle));

    ret = MPU6050_ReadRegs(MPU6050_REG_WHO_AM_I, &who_am_i, 1);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "read WHO_AM_I failed: %s", esp_err_to_name(ret));
        return ret;
    }

    if ((who_am_i & 0x7E) != MPU6050_WHO_AM_I_VAL)
    {
        ESP_LOGE(TAG, "unexpected WHO_AM_I: 0x%02X", who_am_i);
        return ESP_ERR_NOT_FOUND;
    }

    ret = MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x00);       /* 唤醒，使用内部 8MHz 时钟 */
    if (ret == ESP_OK)
    {
        ret = MPU6050_WriteReg(MPU6050_REG_SMPLRT_DIV, 0x09);    /* 采样率 1kHz/(1+9) = 100Hz */
    }
    if (ret == ESP_OK)
    {
        ret = MPU6050_WriteReg(MPU6050_REG_CONFIG, 0x03);        /* DLPF: 加速度 44Hz / 陀螺仪 42Hz */
    }
    if (ret == ESP_OK)
    {
        ret = MPU6050_WriteReg(MPU6050_REG_GYRO_CONFIG, 0x00);   /* 陀螺仪 ±250°/s */
    }
    if (ret == ESP_OK)
    {
        ret = MPU6050_WriteReg(MPU6050_REG_ACCEL_CONFIG, 0x00);  /* 加速度 ±2g */
    }
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "register config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "MPU6050 initialized, addr=0x%02X, SDA=GPIO%d, SCL=GPIO%d",
             MPU6050_I2C_ADDR, (int)MPU6050_I2C_SDA_PIN, (int)MPU6050_I2C_SCL_PIN);

    return ESP_OK;
}

esp_err_t MPU6050_ReadData(MPU6050_Data_t *data)
{
    esp_err_t ret;
    uint8_t buf[14];    /* 加速度 6 字节 + 温度 2 字节 + 陀螺仪 6 字节 */

    if (data == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    ret = MPU6050_ReadRegs(MPU6050_REG_ACCEL_XOUT_H, buf, sizeof(buf));
    if (ret != ESP_OK)
    {
        return ret;
    }

    int16_t accel_x  = (int16_t)((buf[0]  << 8) | buf[1]);
    int16_t accel_y  = (int16_t)((buf[2]  << 8) | buf[3]);
    int16_t accel_z  = (int16_t)((buf[4]  << 8) | buf[5]);
    int16_t temp_raw = (int16_t)((buf[6]  << 8) | buf[7]);
    int16_t gyro_x   = (int16_t)((buf[8]  << 8) | buf[9]);
    int16_t gyro_y   = (int16_t)((buf[10] << 8) | buf[11]);
    int16_t gyro_z   = (int16_t)((buf[12] << 8) | buf[13]);

    data->accel_x = accel_x / MPU6050_ACCEL_LSB_PER_G;
    data->accel_y = accel_y / MPU6050_ACCEL_LSB_PER_G;
    data->accel_z = accel_z / MPU6050_ACCEL_LSB_PER_G;

    data->gyro_x  = gyro_x / MPU6050_GYRO_LSB_PER_DPS;
    data->gyro_y  = gyro_y / MPU6050_GYRO_LSB_PER_DPS;
    data->gyro_z  = gyro_z / MPU6050_GYRO_LSB_PER_DPS;

    data->temp    = temp_raw / MPU6050_TEMP_SENSITIVITY + MPU6050_TEMP_OFFSET;

    return ESP_OK;
}
