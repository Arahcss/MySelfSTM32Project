#ifndef __LEDC_DEVICE_H__
#define __LEDC_DEVICE_H__

#include "driver/gpio.h"
#include "driver/ledc.h"

#define LEDC_PWM_TIMER LEDC_TIMER_0
#define LEDC_PWM_CH0_GPIO GPIO_NUM_1
#define LEDC_PWM_CH0_CHANNEL LEDC_CHANNEL_0
typedef struct ledc
{
    ledc_clk_cfg_t clk_cfg;
    ledc_timer_t timer_num;
    uint32_t freq_hz;
    ledc_timer_bit_t duty_resolution;
    ledc_channel_t channel;
    uint32_t duty;
    int gpio_num;
} ledc_config_t;

void ledc_pwm_init(ledc_config_t *ledc_config);
void ledc_pwm_set_duty(ledc_config_t *ledc_config, uint32_t duty);



#endif