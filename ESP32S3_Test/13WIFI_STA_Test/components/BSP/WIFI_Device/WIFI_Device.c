#include <stdio.h>
#include "WIFI_Device.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"

static const char *TAG = "wifi_sta";

static EventGroupHandle_t s_wifi_event_group;
static esp_netif_t *s_sta_netif;
static volatile bool s_wifi_connected;
static uint8_t s_retry_num;

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_STA_START))
    {
        ESP_LOGI(TAG, "sta start, connecting to \"%s\"", WIFI_SSID);
        esp_wifi_connect();
    }
    else if((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_STA_DISCONNECTED))
    {
        wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)event_data;

        s_wifi_connected = false;

        if(s_retry_num < WIFI_MAX_RETRY)
        {
            s_retry_num++;
            ESP_LOGW(TAG, "disconnected (reason %d), retry %d/%d", event->reason, s_retry_num, WIFI_MAX_RETRY);
            esp_wifi_connect();
        }
        else
        {
            ESP_LOGE(TAG, "disconnected (reason %d), retry limit reached", event->reason);
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
    }
    else if((event_base == IP_EVENT) && (event_id == IP_EVENT_STA_GOT_IP))
    {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;

        s_retry_num = 0;
        s_wifi_connected = true;
        ESP_LOGI(TAG, "got ip: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init(void)
{
    esp_err_t ret = nvs_flash_init();

    if(ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_wifi_event_group = xEventGroupCreate();

    s_sta_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid               = WIFI_SSID,
            .password           = WIFI_PASSWORD,
            .threshold.authmode = WIFI_AUTH_OPEN,
            .pmf_cfg            = {
                .capable        = true,
                .required       = false,
            },
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi initialized in STA mode, ssid: \"%s\"", WIFI_SSID);
}

bool wifi_wait_connected(uint32_t timeout_ms)
{
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdTRUE, pdFALSE, pdMS_TO_TICKS(timeout_ms));

    if(bits & WIFI_CONNECTED_BIT)
    {
        ESP_LOGI(TAG, "connected to \"%s\"", WIFI_SSID);
        return true;
    }

    ESP_LOGE(TAG, "connect failed, check ssid/password and signal");
    return false;
}

bool wifi_is_connected(void)
{
    return s_wifi_connected;
}

int8_t wifi_get_rssi(void)
{
    wifi_ap_record_t ap_info;

    if(!s_wifi_connected)
    {
        ESP_LOGW(TAG, "not connected, rssi unavailable");
        return 0;
    }

    if(esp_wifi_sta_get_ap_info(&ap_info) != ESP_OK)
    {
        ESP_LOGE(TAG, "get ap info failed");
        return 0;
    }

    return ap_info.rssi;
}

bool wifi_get_ip(char *ip_str, size_t len)
{
    esp_netif_ip_info_t ip_info;

    if((ip_str == NULL) || (len == 0) || (s_sta_netif == NULL))
    {
        return false;
    }

    if(esp_netif_get_ip_info(s_sta_netif, &ip_info) != ESP_OK)
    {
        ESP_LOGE(TAG, "get ip info failed");
        return false;
    }

    if(ip_info.ip.addr == 0)
    {
        ESP_LOGW(TAG, "ip not acquired yet");
        return false;
    }

    snprintf(ip_str, len, IPSTR, IP2STR(&ip_info.ip));

    return true;
}
