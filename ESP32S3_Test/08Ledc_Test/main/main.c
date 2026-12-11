#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include <stdint.h>
#include "LEDC_Device.h"
#include "hal/ledc_types.h"
#include "soc/clk_tree_defs.h"

void app_main(void)
{
    uint8_t dir = 1;
    uint16_t LedPwmVal = 0;
    led_init();
    key_init();
    RGB_Init();

    ledc_config_t *ledc_config = malloc(sizeof(ledc_config_t));

    ledc_config->clk_cfg = LEDC_AUTO_CLK;
    ledc_config->timer_num = LEDC_TIMER_0;
    ledc_config->freq_hz = 100;
    ledc_config->duty_resolution = LEDC_TIMER_14_BIT;
    ledc_config->channel = LEDC_CHANNEL_0;
    ledc_config->duty = 0;
    ledc_config->gpio_num = LEDC_PWM_CH0_GPIO;

    while(1)
    {
        vTaskDelay(50);
        if(dir == 1)
        {
            LedPwmVal+= 5;
        }
        else
        {
            LedPwmVal-= 5;
        }
        
        if(LedPwmVal == 100)
        {
            dir = 0;
        }
        else if(LedPwmVal == 0)
        {
            dir = 1;
        }
        ledc_pwm_set_duty(ledc_config, LedPwmVal);
    }
}
