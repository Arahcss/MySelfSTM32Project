#ifndef __WIFI_DEVICE__
#define __WIFI_DEVICE__

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_log.h"

/* 路由器账号，使用前修改 */
#define WIFI_SSID               "your_ssid"
#define WIFI_PASSWORD           "your_password"

/* 断线重连最大次数 */
#define WIFI_MAX_RETRY          5

/* 事件组位定义 */
#define WIFI_CONNECTED_BIT      BIT0
#define WIFI_FAIL_BIT           BIT1

void wifi_init(void);
bool wifi_wait_connected(uint32_t timeout_ms);
bool wifi_is_connected(void);
int8_t wifi_get_rssi(void);
bool wifi_get_ip(char *ip_str, size_t len);

#endif
