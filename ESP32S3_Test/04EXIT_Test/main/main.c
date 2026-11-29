#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "EXIT_Device.h"

void app_main(void)
{
    led_init();
    key_init();
    RGB_Init();
    exit_init();

    while(1)
    {
        
        vTaskDelay(10);
    }
}
