#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "WIFI_Device.h"

#define WIFI_SCAN_INTERVAL  5000    // 扫描间隔，单位 tick（FREERTOS_HZ = 1000）

void app_main(void)
{
    wifi_init();

    while(1)
    {
        WifiScan();
        vTaskDelay(WIFI_SCAN_INTERVAL);
    }
}
