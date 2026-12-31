#include "WIFI_AP_Device.h"

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"

static const char *TAG = "wifi_ap";

static void wifi_ap_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_base != WIFI_EVENT)
    {
        return;
    }

    switch (event_id)
    {
        case WIFI_EVENT_AP_START:
        {
            ESP_LOGI(TAG, "AP started, SSID:%s, channel:%d", WIFI_AP_SSID, WIFI_AP_CHANNEL);
            break;
        }

        case WIFI_EVENT_AP_STOP:
        {
            ESP_LOGI(TAG, "AP stopped");
            break;
        }

        case WIFI_EVENT_AP_STACONNECTED:
        {
            wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
            ESP_LOGI(TAG, "station "MACSTR" join, AID=%d", MAC2STR(event->mac), event->aid);
            break;
        }

        case WIFI_EVENT_AP_STADISCONNECTED:
        {
            wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
            ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d, reason=%d", MAC2STR(event->mac), event->aid, event->reason);
            break;
        }

        default:
        {
            break;
        }
    }
}

void wifi_ap_init(void)
{
    esp_err_t ret;
    wifi_init_config_t wifi_init_config;
    wifi_config_t wifi_config;
    esp_netif_t *ap_netif;

    ret = nvs_flash_init();
    if ((ret == ESP_ERR_NVS_NO_FREE_PAGES) || (ret == ESP_ERR_NVS_NEW_VERSION_FOUND))
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ap_netif = esp_netif_create_default_wifi_ap();
    if (ap_netif == NULL)
    {
        ESP_LOGE(TAG, "create default wifi ap netif failed");
        abort();
    }

    wifi_init_config = (wifi_init_config_t)WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_ap_event_handler, NULL));

    memset(&wifi_config, 0, sizeof(wifi_config));
    memcpy(wifi_config.ap.ssid, WIFI_AP_SSID, sizeof(WIFI_AP_SSID) - 1);
    memcpy(wifi_config.ap.password, WIFI_AP_PASSWORD, sizeof(WIFI_AP_PASSWORD) - 1);
    wifi_config.ap.ssid_len        = sizeof(WIFI_AP_SSID) - 1;
    wifi_config.ap.channel         = WIFI_AP_CHANNEL;
    wifi_config.ap.max_connection  = WIFI_AP_MAX_CONN;
    wifi_config.ap.authmode        = WIFI_AP_AUTHMODE;
    wifi_config.ap.ssid_hidden     = WIFI_AP_SSID_HIDDEN;
    wifi_config.ap.beacon_interval = WIFI_AP_BEACON_INTERVAL;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi ap init finished");
}
