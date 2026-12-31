#ifndef __WIFI_AP_DEVICE_H_
#define __WIFI_AP_DEVICE_H_

#include "esp_wifi.h"

#define WIFI_AP_SSID            "ESP32S3_AP"
#define WIFI_AP_PASSWORD        "12345678"
#define WIFI_AP_CHANNEL         1
#define WIFI_AP_MAX_CONN        4
#define WIFI_AP_AUTHMODE        WIFI_AUTH_WPA2_PSK
#define WIFI_AP_SSID_HIDDEN     0
#define WIFI_AP_BEACON_INTERVAL 100

void wifi_ap_init(void);

#endif
