#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "IRSensor_Device.h"

static const char *TAG = "ir_test";

void app_main(void)
{
    esp_err_t ret;
    uint16_t raw = 0;
    uint16_t mv  = 0;

    ESP_ERROR_CHECK(IRSensor_Device_Init());

    while (1)
    {
        ret = IRSensor_Device_Read(&raw);
        if (ret != ESP_OK)
        {
            ESP_LOGE(TAG, "read raw failed: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        ret = IRSensor_Device_ReadVoltage(&mv);
        if (ret == ESP_OK)
        {
            ESP_LOGI(TAG, "raw = %4u, voltage = %u.%03u V (%u mV)",
                     raw, mv / 1000, mv % 1000, mv);
        }
        else
        {
            ESP_LOGI(TAG, "raw = %4u, voltage unavailable: %s",
                     raw, esp_err_to_name(ret));
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
