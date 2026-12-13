#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "MPU6050_Device.h"

static const char *TAG = "app_main";

void app_main(void)
{
    uint8_t key;
    uint32_t print_tick = 0;
    MPU6050_Data_t mpu_data;

    led_init();
    key_init();
    RGB_Init();

    ESP_ERROR_CHECK(MPU6050_Init());

    while(1)
    {
        key =   KeyScan(0);

        switch(key)
        {
            case BOOT_PRES:
            {
                RGB_Toggle();
                break;
            }   
            default:
                break;
        }

        /* 按键扫描节拍为 10ms，累计 50 次即 500ms 读取并打印一次传感器数据 */
        if(++print_tick >= 50)
        {
            print_tick = 0;

            if(MPU6050_ReadData(&mpu_data) == ESP_OK)
            {
                ESP_LOGI(TAG, "Accel: %.2f %.2f %.2f g | Gyro: %.2f %.2f %.2f dps | Temp: %.2f C",
                         mpu_data.accel_x, mpu_data.accel_y, mpu_data.accel_z,
                         mpu_data.gyro_x, mpu_data.gyro_y, mpu_data.gyro_z,
                         mpu_data.temp);
            }
            else
            {
                ESP_LOGW(TAG, "MPU6050 read failed");
            }
        }

        vTaskDelay(10);
    }
}
