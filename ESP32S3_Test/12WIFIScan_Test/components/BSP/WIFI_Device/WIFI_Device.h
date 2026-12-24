#ifndef __WIFI_DEVICE__
#define __WIFI_DEVICE__

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_log.h"

void wifi_init(void);
void WifiScan(void);

#endif
