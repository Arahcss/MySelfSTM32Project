#include "GPTIM_Device.h"

static bool IRAM_ATTR timer_group_isr_callback(void *arg)
{
    timg_config_t *user_data = (timg_config_t *)arg;
    BaseType_t hp_task_woken = pdFALSE;

    user_data->timer_count_value = timer_group_get_counter_value_in_isr(user_data->timer_group, user_data->timer_idx);

    if(user_data->auto_reload != TIMER_AUTORELOAD_EN)
    {
        user_data->alarm_value += user_data->timing_time;
        timer_group_set_alarm_value_in_isr(user_data->timer_group, user_data->timer_idx, user_data->alarm_value);
    }

    /* 中断里不能调用 RMT/LED 刷新这类阻塞 API，只通知任务去处理 */
    if(user_data->notify_task)
    {
        vTaskNotifyGiveFromISR(user_data->notify_task, &hp_task_woken);
    }

    return hp_task_woken == pdTRUE;
}

void timg_init(timg_config_t *timg_config)
{
    uint32_t clk_src_hz = 0;
    timer_config_t timer_config = {0};
    
    esp_clk_tree_src_get_freq_hz(timg_config->clk_src, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &clk_src_hz);
    timer_config.alarm_en = TIMER_ALARM_EN;
    timer_config.auto_reload = timg_config->auto_reload;
    timer_config.clk_src = timg_config->clk_src;
    timer_config.counter_en = TIMER_COUNT_UP;
    timer_config.divider = clk_src_hz / 1000000;

    ESP_ERROR_CHECK(timer_init(timg_config->timer_group, timg_config->timer_idx, &timer_config));

    ESP_ERROR_CHECK(timer_set_counter_value(timg_config->timer_group, timg_config->timer_idx, 0));

    ESP_ERROR_CHECK(timer_set_alarm_value(timg_config->timer_group, timg_config->timer_idx, timg_config->alarm_value));

    ESP_ERROR_CHECK(timer_enable_intr(timg_config->timer_group, timg_config->timer_idx));

    ESP_ERROR_CHECK(timer_isr_callback_add(timg_config->timer_group, timg_config->timer_idx, timer_group_isr_callback, timg_config, 0));

    ESP_ERROR_CHECK(timer_start(timg_config->timer_group, timg_config->timer_idx));
}
