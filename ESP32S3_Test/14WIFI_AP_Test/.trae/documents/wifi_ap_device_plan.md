# WIFI_AP_Device 热点驱动实现计划

## 一、摘要

在当前 ESP32-S3 工程（ESP-IDF 5.5.6）中，为 BSP 层补齐 Wi-Fi SoftAP（热点）驱动，代码写在
`components/BSP/WIFI_AP_Device/WIFI_AP_Device.c` 与 `WIFI_AP_Device.h`（当前两个文件均为空）。

对外只暴露一个无参初始化接口 `wifi_ap_init(void)`；热点参数（SSID/密码/信道/最大连接数/加密方式）通过头文件宏配置。
另外需要修改 `components/BSP/CMakeLists.txt` 的 `requires` 列表补充 Wi-Fi 相关组件依赖（已确认允许）。

不改 `main/main.c`，是否在应用层调用 `wifi_ap_init()` 由用户自行决定。

## 二、现状分析

| 项目 | 现状 |
| --- | --- |
| `WIFI_AP_Device.h` / `.c` | 均为空文件，需从零实现 |
| `components/BSP/CMakeLists.txt` | `src_dirs`/`include_dirs` 已包含 `WIFI_AP_Device`；`requires` 仅有 `driver`、`led_strip` |
| `main/main.c` | 只初始化 LED / KEY / RGB，未涉及 Wi-Fi |
| `sdkconfig` | `CONFIG_ESP_WIFI_ENABLED=y`、`CONFIG_ESP_WIFI_SOFTAP_SUPPORT=y`、`CONFIG_ESP_WIFI_NVS_ENABLED=y`、`CONFIG_LWIP_ENABLE=y`、`CONFIG_ESP_WIFI_ENABLE_WPA3_SAE=y`、`CONFIG_IDF_INIT_VERSION="5.5.6"`，无需改 sdkconfig |
| 目标芯片 | `CONFIG_IDF_TARGET="esp32s3"`，双核 240MHz，`CONFIG_FREERTOS_HZ=1000` |

代码风格参考现有驱动（`Led_Device` / `Key_Device` / `RGB_Device`）：
4 空格缩进、`#ifndef __XXX_H_` 守卫、字段赋值用对齐的 `=`、日志用 `ESP_LOGx` + 文件级 `static const char *TAG`、
函数名小写下划线（如 `led_init`、`key_init`）。

## 三、变更内容

### 1. `components/BSP/WIFI_AP_Device/WIFI_AP_Device.h`（新建内容）

- 头文件守卫：`__WIFI_AP_DEVICE_H_`
- 引入 `esp_wifi.h`（宏 `WIFI_AUTH_WPA2_PSK` 需要）
- 热点参数宏：

```c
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
```

说明：
- 密码必须 ≥ 8 位才能使用 `WIFI_AUTH_WPA2_PSK`，默认 `"12345678"`。
- `WIFI_AP_MAX_CONN` 取值范围 1~10，默认 4。
- `WIFI_AP_SSID_HIDDEN` 为 0/1，对应 `wifi_ap_config_t.ssid_hidden`。

### 2. `components/BSP/WIFI_AP_Device/WIFI_AP_Device.c`（新建内容）

头文件包含：`WIFI_AP_Device.h`、`esp_log.h`、`esp_err.h`、`esp_netif.h`、`esp_event.h`、`nvs_flash.h`。

**(a) 事件回调**：只看 `WIFI_EVENT` 基类，处理 4 个事件并打日志

- `WIFI_EVENT_AP_START`：打印 SSID / 信道
- `WIFI_EVENT_AP_STOP`：打印已停止
- `WIFI_EVENT_AP_STACONNECTED`：打印客户端 MAC（`MACSTR`/`MAC2STR`）与 AID
- `WIFI_EVENT_AP_STADISCONNECTED`：打印 MAC、AID、reason

**(b) 初始化流程**（顺序严格按 ESP-IDF 推荐顺序）：

1. `nvs_flash_init()`；若返回 `ESP_ERR_NVS_NO_FREE_PAGES` 或 `ESP_ERR_NVS_NEW_VERSION_FOUND`，
   则 `nvs_flash_erase()` 后重新 `nvs_flash_init()`（`CONFIG_ESP_WIFI_NVS_ENABLED=y`，Wi-Fi 依赖 NVS）
2. `esp_netif_init()`
3. `esp_event_loop_create_default()`
4. `esp_netif_create_default_wifi_ap()`（内部会启动 DHCP Server，默认网段 192.168.4.1/24）
5. `esp_wifi_init(&init_config)`，`init_config = WIFI_INIT_CONFIG_DEFAULT()`
6. `esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_ap_event_handler, NULL)`
7. 填充 `wifi_config_t`（使用指定初始化器，SSID/密码直接由宏字符串初始化，`ssid_len` 保持 0 由底层按 strlen 处理）
8. `esp_wifi_set_mode(WIFI_MODE_AP)` → `esp_wifi_set_config(WIFI_IF_AP, &wifi_config)` → `esp_wifi_start()`
9. 每一步用 `ESP_ERROR_CHECK()`（接口返回 void，出错直接 abort 打印位置）

完整目标代码：

```c
#include "WIFI_AP_Device.h"

#include "esp_log.h"
#include "esp_err.h"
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
```

代码要点说明：
- 用 `memcpy` + `ssid_len` 而不是指定初始化器，是为了让 SSID 长度严格等于宏字符串长度，避免定长数组末尾补零导致的 SSID 长度歧义。
- 需要在 `.c` 中包含 `<string.h>`（`memset`/`memcpy`）。
- `esp_netif_create_default_wifi_ap()` 返回 NULL 时用 `ESP_LOGE` + `abort()`，与 `ESP_ERROR_CHECK` 失败行为一致。
- 不注册 `IP_EVENT`，不做 STA 侧逻辑（本驱动只做 AP）。

### 3. `components/BSP/CMakeLists.txt`（修改 1 处）

`requires` 追加 Wi-Fi 相关组件，改后为：

```cmake
set(requires
    driver
    led_strip
    esp_wifi
    esp_netif
    esp_event
    nvs_flash
)
```

其余内容（`src_dirs`、`include_dirs`、`component_compile_options`）不动。

## 四、假设与决策

1. **只做 SoftAP**，不做 STA/STA+AP 共存；`esp_wifi_set_mode(WIFI_MODE_AP)`。
2. **NVS 初始化放在驱动内部**，因为 `main.c` 不在修改范围内，调用方无需再关心 NVS。
3. **不修改 `main.c`**：`wifi_ap_init()` 由用户自行在 `app_main()` 中调用（`main/CMakeLists.txt` 已 `REQUIRES BSP`，头文件可直接包含）。
4. **参数用宏写死**（用户已选择），默认 SSID `ESP32S3_AP`、密码 `12345678`、信道 1、最大 4 个客户端、WPA2-PSK。
5. **不调用 `esp_wifi_set_storage()`**，沿用默认 `WIFI_STORAGE_FLASH`（每次配置一致，无副作用）。
6. **不做 deinit / stop / 客户端数量查询**（按确认的"基础 AP + 事件日志"范围）。
7. **不修改 sdkconfig**：现有配置已开启 Wi-Fi、SoftAP、LWIP、NVS。
8. **不做编译与烧录测试**：按用户要求由用户自行验证，本次只交付代码。

## 五、验证步骤（由用户执行）

1. 编译：
   ```
   idf.py build
   ```
   预期：无 error（新增的 `requires` 保证 `esp_wifi.h` 等头文件可见）。

2. 在 `main.c` 中加上 `#include "WIFI_AP_Device.h"` 并在 `app_main()` 里调用 `wifi_ap_init();` 后烧录：
   ```
   idf.py -p <PORT> flash monitor
   ```

3. 串口预期日志：
   ```
   I (xxx) wifi_ap: AP started, SSID:ESP32S3_AP, channel:1
   I (xxx) wifi_ap: wifi ap init finished
   ```
   手机连接 `ESP32S3_AP`（密码 `12345678`）后预期出现：
   ```
   I (xxx) wifi_ap: station xx:xx:xx:xx:xx:xx join, AID=1
   ```
   断开后预期出现 `station ... leave, AID=1, reason=...`。

4. 手机应能获取到 `192.168.4.x` 的 IP（DHCP Server 由 `esp_netif_create_default_wifi_ap()` 自动创建）。

## 六、风险提示

- 若用户工程中其他位置也调用了 `nvs_flash_init()` 或 `esp_event_loop_create_default()`，重复调用会返回
  `ESP_ERR_INVALID_STATE` 并被 `ESP_ERROR_CHECK` 拦截。当前 `main.c` 未做这些初始化，因此无冲突；
  后续若应用层加了自己的 NVS/事件循环初始化，需要把驱动内的对应步骤去掉。
