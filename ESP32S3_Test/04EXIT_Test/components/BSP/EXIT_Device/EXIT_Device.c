#include "EXIT_Device.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "exit";
static TaskHandle_t exit_task_handle = NULL;

static void exit_task(void *arg)
{
    while(1)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);        /* 等待中断通知 */

        vTaskDelay(pdMS_TO_TICKS(20));                  /* 20ms 去抖窗口 */

        if(gpio_get_level(BOOT_INT_GPIO_PIN) == 0)      /* 确认真实按下 */
        {
            RGB_Toggle();                               /* 在任务上下文点灯 */

            while(gpio_get_level(BOOT_INT_GPIO_PIN) == 0)   /* 等待松手 */
            {
                vTaskDelay(pdMS_TO_TICKS(10));
            }

            ulTaskNotifyTake(pdTRUE, 0);                /* 丢弃抖动累积的通知 */
        }
    }
}

static void IRAM_ATTR exit_gpio_isr_handler(void *arg)
{
    BaseType_t high_task_woken = pdFALSE;

    if(exit_task_handle != NULL)
    {
        vTaskNotifyGiveFromISR(exit_task_handle, &high_task_woken);
    }

    portYIELD_FROM_ISR(high_task_woken);
}

void exit_init(void)
{
    gpio_config_t gpio_init_struct;
    gpio_init_struct.intr_type      =   GPIO_INTR_NEGEDGE;
    gpio_init_struct.mode           =   GPIO_MODE_INPUT;
    gpio_init_struct.pull_down_en   =   GPIO_PULLDOWN_DISABLE;
    gpio_init_struct.pull_up_en     =   GPIO_PULLUP_ENABLE;
    gpio_init_struct.pin_bit_mask   =   1ull << BOOT_INT_GPIO_PIN;

    ESP_ERROR_CHECK(gpio_config(&gpio_init_struct));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    BaseType_t ret = xTaskCreate(exit_task, "exit_task", 3072, NULL, 5, &exit_task_handle);
    if(ret != pdPASS)
    {
        ESP_LOGE(TAG, "create exit_task failed");
        return;
    }

    ESP_ERROR_CHECK(gpio_isr_handler_add(BOOT_INT_GPIO_PIN, exit_gpio_isr_handler, NULL));
}
