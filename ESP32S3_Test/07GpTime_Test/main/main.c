#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "GPTIM_Device.h"

void app_main(void)
{
    timg_config_t *timgr_config = malloc(sizeof(timg_config_t));

    timgr_config->timer_count_value = 0;
    timgr_config->clk_src = TIMER_SRC_CLK_DEFAULT;
    timgr_config->timer_group = TIMER_GROUP_0;
    timgr_config->timer_idx = TIMER_0;
    timgr_config->timing_time = 1000000;
    timgr_config->alarm_value = timgr_config->timing_time;
    timgr_config->auto_reload = TIMER_AUTORELOAD_EN;
    timgr_config->notify_task = xTaskGetCurrentTaskHandle();

    RGB_Init();
    timg_init(timgr_config);

    while(1)
    {
        /* 等待定时器中断通知，RGB 刷新在任务上下文里执行 */
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        ESP_LOGI("TIMER", "timer_count_value: %llu", timgr_config->timer_count_value);
        RGB_Toggle();
    }
}
