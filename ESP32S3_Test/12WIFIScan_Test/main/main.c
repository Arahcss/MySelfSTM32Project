#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "WIFI_Device.h"
#include "esp_wifi.h"

void app_main(void)
{
    led_init();
    key_init();
    RGB_Init();
    wifi_init();

    uint8_t key;

    while(1)
    {
        key =   KeyScan(0);

        switch(key)
        {
            case BOOT_PRES:
            {
                WifiScan();
                RGB_Toggle();
                break;
            }   
            default:
                break;
        }
        vTaskDelay(10);
    }
}
