# WIFI 扫描驱动实现计划

## 1. 概述

在 `components/BSP/WIFI_Device/` 下实现一个"扫描可用 WiFi"的板级驱动，接口暴露在 [WIFI_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/WIFI_Device/WIFI_Device.h)，实现在 [WIFI_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/WIFI_Device/WIFI_Device.c)。

驱动风格严格对齐现有 BSP 驱动（`key_init()`/`KeyScan()`、`RGB_Init()`、`static const char *TAG` + `ESP_LOGI`、`ESP_ERROR_CHECK`）。

驱动提供的对外接口（共 2 个）：

| 函数 | 说明 |
| --- | --- |
| `void wifi_init(void)` | 自包含初始化：NVS → netif → 默认事件循环 → WiFi STA → start。只需调用一次。 |
| `void WifiScan(void)` | 同步阻塞扫描全部信道，结果通过 `ESP_LOGI` 打印到串口，不返回数据。 |

## 2. 现状分析（已核验的事实）

- 目标芯片 ESP32-S3（`CONFIG_IDF_TARGET="esp32s3"`），ESP-IDF 版本 **5.5.6**（`dependencies.lock`），Flash 16MB，自定义分区表 `partitions-16MiB.csv`，其中 `nvs,data,nvs,0x9000,0x6000` 已存在 → NVS 可用。
- WiFi 已在 sdkconfig 中启用：`CONFIG_ESP_WIFI_ENABLED=y`、`CONFIG_ESP_WIFI_NVS_ENABLED=y`、`CONFIG_ESP_WIFI_SOFTAP_SUPPORT=y`、`CONFIG_FREERTOS_HZ=1000`。
- [WIFI_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/WIFI_Device/WIFI_Device.c) 与 [WIFI_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/WIFI_Device/WIFI_Device.h) 均为**空文件**，目录内无独立 CMakeLists.txt。
- [CMakeLists.txt](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/CMakeLists.txt) 的 `src_dirs` / `include_dirs` **未包含** `WIFI_Device`（必须补），`requires` 已有 `esp_wifi`，但缺 `nvs_flash`、`esp_netif`、`esp_event`。
- 工程内无任何既有 WiFi 代码、无 `bsp.h` 汇总头文件、无 LCD/显示组件 → 扫描结果只能走串口日志。
- 现有驱动风格参考：[Key_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/Key_Device/Key_Device.h) 使用 `#ifndef __KEY_DEVICE__` 保护宏、无 `extern "C"`；[RGB_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/RGB_Device/RGB_Device.c) 使用 `static const char *TAG` + `ESP_ERROR_CHECK` + `ESP_LOGI`。
- [main.c](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/main/main.c) 为 `app_main` 内 `while(1)` + `KeyScan(0)` + `vTaskDelay(10)`；已 `#include "esp_wifi.h"` 但未使用。
- IDF 环境：`D:\ESP-IDF\v5.5.6\esp-idf`，串口 `COM7`，JTAG 烧录。

## 3. 决策记录

| 决策点 | 结论 |
| --- | --- |
| 扫描方式 | **同步阻塞**：`esp_wifi_scan_start(&cfg, true)`，扫描完成后在同一函数内取结果。 |
| 结果交付 | **仅串口日志**：`ESP_LOGI` 打印序号 / SSID / 信道 / RSSI / 加密方式，不提供数据返回接口。 |
| 初始化职责 | **驱动内自包含**：`wifi_init()` 内部完成 NVS、netif、默认事件循环、WiFi STA 初始化与启动。 |
| WiFi 模式 | `WIFI_MODE_STA`（仅扫描，不连接 AP）。 |
| NVS 存储策略 | `WIFI_STORAGE_RAM`，避免扫描驱动写 NVS。 |
| 扫描范围 | 全信道（`channel = 0`）、显示隐藏 SSID（`show_hidden = true`）、主动扫描（`scan_type` 取 0 默认值，`scan_time` 留 0 使用 IDF 默认时长）。 |
| 结果缓存 | 用 `calloc(ap_count, sizeof(wifi_ap_record_t))` 精确分配，打印完 `free`。 |
| 命名风格 | 沿用工程习惯：`wifi_init()`（对齐 `key_init`/`led_init`）、`WifiScan()`（对齐 `KeyScan`）；文件内私有函数首字母大写 `WifiAuthModeStr()`。 |

## 4. 变更清单

### 4.1 `components/BSP/WIFI_Device/WIFI_Device.h`（新建内容，当前为空文件）

```c
#ifndef __WIFI_DEVICE__
#define __WIFI_DEVICE__

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_log.h"

void wifi_init(void);
void WifiScan(void);

#endif
```

### 4.2 `components/BSP/WIFI_Device/WIFI_Device.c`（新建内容，当前为空文件）

```c
#include <stdlib.h>
#include "WIFI_Device.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"

static const char *TAG = "wifi_scan";

static const char *WifiAuthModeStr(wifi_auth_mode_t authmode)
{
    switch(authmode)
    {
        case WIFI_AUTH_OPEN:            return "OPEN";
        case WIFI_AUTH_WEP:             return "WEP";
        case WIFI_AUTH_WPA_PSK:         return "WPA_PSK";
        case WIFI_AUTH_WPA2_PSK:        return "WPA2_PSK";
        case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA_WPA2_PSK";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2_ENTERPRISE";
        case WIFI_AUTH_WPA3_PSK:        return "WPA3_PSK";
        case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2_WPA3_PSK";
        case WIFI_AUTH_WAPI_PSK:        return "WAPI_PSK";
        case WIFI_AUTH_OWE:             return "OWE";
        case WIFI_AUTH_WPA3_ENT_192:    return "WPA3_ENT_192";
        default:                        return "UNKNOWN";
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
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi initialized in STA mode");
}

void WifiScan(void)
{
    uint16_t ap_count = 0;
    wifi_scan_config_t scan_config = {
        .ssid        = NULL,
        .bssid       = NULL,
        .channel     = 0,
        .show_hidden = true,
    };

    ESP_ERROR_CHECK(esp_wifi_scan_start(&scan_config, true));
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));

    ESP_LOGI(TAG, "%d AP found", ap_count);

    if(ap_count == 0)
    {
        return;
    }

    wifi_ap_record_t *ap_records = (wifi_ap_record_t *)calloc(ap_count, sizeof(wifi_ap_record_t));

    if(ap_records == NULL)
    {
        ESP_LOGE(TAG, "no memory for %d AP records", ap_count);
        return;
    }

    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_records));

    ESP_LOGI(TAG, "num | SSID                             | channel | RSSI | authmode");
    ESP_LOGI(TAG, "----+----------------------------------+---------+------+-----------------");

    for(uint16_t i = 0; i < ap_count; i++)
    {
        ESP_LOGI(TAG, "%-3d | %-32s | %-7d | %-4d | %s",
                 i,
                 (const char *)ap_records[i].ssid,
                 ap_records[i].primary,
                 ap_records[i].rssi,
                 WifiAuthModeStr(ap_records[i].authmode));
    }

    free(ap_records);

    ESP_LOGI(TAG, "scan done");
}
```

要点说明：

- `nvs_flash_init()` 失败时对 `ESP_ERR_NVS_NO_FREE_PAGES` / `ESP_ERR_NVS_NEW_VERSION_FOUND` 擦除重试，这是 IDF 官方示例的标准处理（首次烧录/改分区表后必然遇到）。
- `esp_netif_create_default_wifi_sta()` 返回值有意不 `ESP_ERROR_CHECK`（重复创建会返回 NULL 或旧句柄），与 IDF `wifi/scan` 示例一致。
- `esp_wifi_scan_get_ap_records()` 会同时在内部释放扫描缓存，不调用会泄漏，故必须在取到数量后调用。
- SSID 字段类型为 `uint8_t[33]`，显式 `(const char *)` 转换后传 `%s`，避免 `-Wformat` 的 `unsigned char *` 告警。

### 4.3 `components/BSP/CMakeLists.txt`（修改）

在 `src_dirs` 与 `include_dirs` 中加入 `WIFI_Device`；在 `requires` 中补 `nvs_flash`、`esp_netif`、`esp_event`（这三者是 `esp_wifi` 的私有依赖，不会传递到本组件，必须显式声明）：

```cmake
set(src_dirs
    LED_Device
    Key_Device
    RGB_Device
    WIFI_Device
)

set(include_dirs
    LED_Device
    Key_Device
    RGB_Device
    WIFI_Device
)

set(requires
    driver
    led_strip
    esp_wifi
    nvs_flash
    esp_netif
    esp_event
)
```

其余行（`idf_component_register`、`component_compile_options`）保持不变。

### 4.4 `main/main.c`（小幅接线，用于上电即可验证）

- 新增 `#include "WIFI_Device.h"`。
- `app_main()` 中 `RGB_Init();` 之后调用 `wifi_init();`。
- `case BOOT_PRES:` 分支内在 `RGB_Toggle();` 前调用 `WifiScan();`（按 BOOT 键触发一次扫描）。
- 原有的 `#include "esp_wifi.h"` 保持不动（虽已冗余，但不在本次改动范围内）。

```c
    led_init();
    key_init();
    RGB_Init();
    wifi_init();
...
            case BOOT_PRES:
            {
                WifiScan();
                RGB_Toggle();
                break;
            }
```

## 5. 假设与约束

- 只做扫描，不做连接/配网/断开；不引入 `esp_wifi_connect`、事件回调、非易失性配置。
- 同步阻塞扫描会占用调用线程约 1~2 秒（全信道主动扫描），期间 `app_main` 的按键循环停止响应；该行为是用户明确选择的取舍，不在本轮优化。
- 隐藏 SSID 的 AP 打印为空 SSID 行，属预期现象。
- 扫描结果不落地存储，不做去重/排序。
- 不新增独立 `CMakeLists.txt`，由 `components/BSP` 统一注册（对齐现有驱动）。
- 不新增文档、不改 `sdkconfig`、不改分区表。

## 6. 验证步骤

1. 在 ESP-IDF 环境编译：
   PowerShell 中先 `D:\ESP-IDF\v5.5.6\esp-idf\export.ps1`，再在工程根目录执行 `idf.py build`。
   期望：`WIFI_Device.c` 编译无误，无 `-Wformat` 告警，链接通过，`First_Test.bin` 生成。
2. 烧录并看日志：`idf.py -p COM7 flash monitor`（115200）。
   期望串口出现：
   - `I (...) wifi_scan: wifi initialized in STA mode`
   - 按下 BOOT 键后出现 `I (...) wifi_scan: N AP found` + 表头 + 每条 `序号 | SSID | 信道 | RSSI | 加密方式` + `scan done`。
   - 表中 SSID 与周围实际热点一致（可用手机热点交叉对比），信道与 RSSI 数值合理（-30 ~ -95 dBm）。
3. 连续按键多次，确认每次都能重新扫描且无内存泄漏迹象（`heap_caps_get_free_size` 稳定，非必须）。

## 7. 风险与回退

- 若 `esp_netif_init()` 与工程后续添加的组件重复初始化，会返回 `ESP_ERR_INVALID_STATE`；届时改为在工程层统一初始化，`wifi_init()` 只保留 WiFi 部分。
- 若编译报找不到 `nvs_flash.h` / `esp_netif.h` / `esp_event.h`，即为 4.3 中 `requires` 未生效，检查 `components/BSP/CMakeLists.txt` 保存后是否触发完整重配（必要时 `idf.py fullclean`）。
- 回退方式：删除 `main/main.c` 中的三处接线即可让驱动不被调用（驱动本身编译通过不会产生运行影响）。
