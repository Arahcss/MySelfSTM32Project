#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "WIFI_Device.h"

static const char *TAG = "wifi_test";

#define WIFI_CONNECT_TIMEOUT    15000   // 等待连接路由器的超时时间，单位 ms
#define WIFI_INFO_INTERVAL      3000    // IP 与 RSSI 的打印间隔，单位 ms
#define WIFI_INFO_TICK_COUNT    (WIFI_INFO_INTERVAL / 10)   // 主循环周期为 10ms

void app_main(void)
{
    char ip_str[16];
    uint32_t info_tick = 0;

    led_init();
    key_init();
    RGB_Init();

    wifi_init();

    if(wifi_wait_connected(WIFI_CONNECT_TIMEOUT))
    {
        if(wifi_get_ip(ip_str, sizeof(ip_str)))
        {
            ESP_LOGI(TAG, "connected, ip: %s, rssi: %d dBm", ip_str, wifi_get_rssi());
        }
        else
        {
            ESP_LOGW(TAG, "connected, but ip not ready");
        }
    }
    else
    {
        ESP_LOGE(TAG, "connect to \"%s\" failed", WIFI_SSID);
    }

    uint8_t key;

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

        if(++info_tick >= WIFI_INFO_TICK_COUNT)
        {
            info_tick = 0;

            if(wifi_is_connected() && wifi_get_ip(ip_str, sizeof(ip_str)))
            {
                ESP_LOGI(TAG, "ip: %s, rssi: %d dBm", ip_str, wifi_get_rssi());
            }
            else
            {
                ESP_LOGW(TAG, "wifi not connected");
            }
        }

        vTaskDelay(10);
    }
}
