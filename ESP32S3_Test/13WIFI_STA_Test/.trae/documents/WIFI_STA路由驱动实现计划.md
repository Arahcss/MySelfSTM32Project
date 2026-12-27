# WIFI STA（连接路由器）驱动实现计划

## 一、目标概述

在 [WIFI_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/13WIFI_STA_Test/components/BSP/WIFI_Device/WIFI_Device.h) 与 [WIFI_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/13WIFI_STA_Test/components/BSP/WIFI_Device/WIFI_Device.c)（当前均为空文件）中实现 ESP32-S3 以 **STA 模式连接外部路由器** 的 WIFI 驱动：

- SSID / 密码在头文件中以宏定义（用户已确认）
- `wifi_init()` 一次性完成 NVS、netif、事件循环、WIFI 初始化并触发连接（非阻塞）
- 断线自动重连（重试次数用宏控制）
- 对外提供连接状态查询、连接结果等待、RSSI、IP 获取接口
- 同步修改 [components/BSP/CMakeLists.txt](file:///d:/zhuomian/32project/ESP32S3_Test/13WIFI_STA_Test/components/BSP/CMakeLists.txt) 注册组件与依赖（用户已确认允许）

本次 **不修改** `main/main.c`（用户只要求写驱动），`main.c` 后续自行调用 `wifi_init()` 即可。

## 二、现状分析

| 项目 | 现状 |
| --- | --- |
| WIFI_Device.h / .c | 均为空文件，需从零实现 |
| components/BSP/CMakeLists.txt | `src_dirs` / `include_dirs` 只有 LED、Key、RGB，**未包含 WIFI_Device**；`requires` 只有 `driver`、`led_strip` |
| main/CMakeLists.txt | `REQUIRES BSP`，因此只要 BSP 注册了 WIFI_Device，main 就能 `#include "WIFI_Device.h"` |
| sdkconfig | 已开启 `CONFIG_ESP_WIFI_ENABLED=y`、`CONFIG_LWIP_DHCPS=y`、`CONFIG_ESP_WIFI_SOFTAP_SUPPORT=y`，STA 所需配置齐全，无需改 sdkconfig |
| 编码风格（参考 Key/Led/RGB 驱动） | 4 空格缩进、结构体成员赋值使用空格对齐、函数名小写下划线、TAG 字符串小写、注释用中文 |
| 参考实现 | 同级工程 [12WIFIScan_Test/WIFI_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/12WIFIScan_Test/components/BSP/WIFI_Device/WIFI_Device.c) 已有 `wifi_init()` 骨架（NVS 擦除兜底 + netif + event loop + STA 模式），本计划沿用其风格并扩展为完整连接驱动 |
| IDF 环境 | ESP-IDF v5.x（`led_strip` 走 `led_strip_new_rmt_device`，`wifi_scan_config_t.show_hidden`，组件依赖方式为 `REQUIRES`） |

## 三、具体改动

### 3.1 `components/BSP/WIFI_Device/WIFI_Device.h`

保持既有头文件守卫命名风格 `__WIFI_DEVICE__`，内容包含：

```c
#ifndef __WIFI_DEVICE__
#define __WIFI_DEVICE__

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
```

要点：
- `WIFI_SSID` / `WIFI_PASSWORD` 作为默认账号宏，用户直接改这里即可（不再有参传入）
- 返回 `bool` 的接口需 `#include <stdbool.h>`（经 freertos 头已间接包含，仍显式引入以防裁剪）
- 所有接口在 .c 中以 `ESP_LOGE(TAG, ...)` 打印失败原因，不弹 `ESP_ERROR_CHECK` 导致整机重启的接口只用于初始化阶段

### 3.2 `components/BSP/WIFI_Device/WIFI_Device.c`

内部静态状态：

```c
static const char *TAG = "wifi_sta";
static EventGroupHandle_t s_wifi_event_group;
static esp_netif_t *s_sta_netif;
static volatile bool s_wifi_connected;
static uint8_t s_retry_num;
```

事件回调 `wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)`：

| 事件 | 处理 |
| --- | --- |
| `WIFI_EVENT_STA_START` | `esp_wifi_connect()` |
| `WIFI_EVENT_STA_DISCONNECTED` | 置 `s_wifi_connected = false`；`s_retry_num < WIFI_MAX_RETRY` 时打印原因 `event->reason` 并重连，否则置 `WIFI_FAIL_BIT` |
| `IP_EVENT_STA_GOT_IP` | 从 `ip_event_got_ip_t` 打印 `IP2STR(&event->ip_info.ip)`；`s_retry_num = 0`、`s_wifi_connected = true`、置 `WIFI_CONNECTED_BIT` |

`void wifi_init(void)` 步骤（每步 `ESP_ERROR_CHECK`，与 12WIFIScan_Test 一致）：

1. `nvs_flash_init()`，若返回 `ESP_ERR_NVS_NO_FREE_PAGES` / `ESP_ERR_NVS_NEW_VERSION_FOUND` 则 `nvs_flash_erase()` 后重试
2. `esp_netif_init()`、`esp_event_loop_create_default()`
3. `s_wifi_event_group = xEventGroupCreate()`
4. `s_sta_netif = esp_netif_create_default_wifi_sta()`
5. `esp_wifi_init(&(wifi_init_config_t)WIFI_INIT_CONFIG_DEFAULT())`
6. 注册回调：`esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, ...)` 与 `(IP_EVENT, IP_EVENT_STA_GOT_IP, ...)`
7. `esp_wifi_set_mode(WIFI_MODE_STA)`、`esp_wifi_set_storage(WIFI_STORAGE_RAM)`
8. 组 `wifi_config_t`：
   - `.sta.ssid = WIFI_SSID`、`.sta.password = WIFI_PASSWORD`
   - `.sta.threshold.authmode = WIFI_AUTH_OPEN`（允许 WPA/WPA2/WPA3 全部路由器，避免阈值过严导致连不上；具体强度由路由器决定）
   - `.sta.pmf_cfg = { .capable = true, .required = false }`（兼容 WPA3）
9. `esp_wifi_set_config(WIFI_IF_STA, &wifi_config)`
10. `esp_wifi_start()`（连接在 STA_START 事件里触发，函数本身不阻塞）
11. 打印 `TAG` 日志：正在连接 `WIFI_SSID`

其余接口实现：

| 接口 | 行为 |
| --- | --- |
| `bool wifi_wait_connected(uint32_t timeout_ms)` | `xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT \| WIFI_FAIL_BIT, pdTRUE, pdFALSE, pdMS_TO_TICKS(timeout_ms))`；命中 CONNECTED 返回 `true` 并打印成功日志，命中 FAIL 或超时返回 `false` 并 `ESP_LOGE` 提示检查 SSID/密码/信号 |
| `bool wifi_is_connected(void)` | 直接返回 `s_wifi_connected` |
| `int8_t wifi_get_rssi(void)` | `esp_wifi_sta_get_ap_info()` 取 `rssi`；未连接或失败返回 0 并打日志 |
| `bool wifi_get_ip(char *ip_str, size_t len)` | `esp_netif_get_ip_info(s_sta_netif, ...)` 后 `snprintf(ip_str, len, IPSTR, IP2STR(&ip_info.ip))`；参数非法或未获取到 IP 返回 `false` |

补充约束：
- `esp_wifi_sta_get_ap_info` 前判断 `s_wifi_connected`，避免未连接时刷错误日志
- 不使用 `ESP_ERROR_CHECK` 包裹运行期查询接口（RSSI/IP 获取失败只打日志）
- 不新增任何动态内存分配，无新增任务

### 3.3 `components/BSP/CMakeLists.txt`

按现有格式追加（不改变其它行）：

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

### 3.4 不修改的文件

- `main/main.c`：保持现有 LED/Key/RGB 逻辑；`wifi_init()` 由用户后续按需调用（如需在 main 中验证，可在 `app_main()` 开头加 `wifi_init();` 与 `wifi_wait_connected(15000);`，本计划默认不加）
- `sdkconfig`：WIFI 相关选项已满足 STA 需求
- `WIFI_SSID` / `WIFI_PASSWORD` 的实际值：用户需替换为真实路由器账号，计划中保留占位符

## 四、假设与决策

| 编号 | 决策 | 理由 |
| --- | --- | --- |
| D1 | 工作模式 = STA 连接外部路由器 | 用户已确认；工程名 `13WIFI_STA_Test` 一致 |
| D2 | 账号用头文件宏 | 用户已确认；与 12WIFIScan_Test 无参 `wifi_init()` 风格一致 |
| D3 | 允许修改 `components/BSP/CMakeLists.txt` | 用户已确认，否则组件不参与编译 |
| D4 | 提供 5 个对外接口（init / wait_connected / is_connected / get_rssi / get_ip） | 覆盖“连接是否成功、IP 是多少、信号强度”三个最常用验证点，不过度设计 |
| D5 | 断线重连 `WIFI_MAX_RETRY = 5`，超过后置 FAIL 位不再重连 | 与 IDF 官方 `wifi station` example 行为一致，fail 位可被 `wifi_wait_connected` 感知 |
| D6 | `threshold.authmode = WIFI_AUTH_OPEN` | 避免 WPA/WPA2 混合或 WPA3 路由器被阈值拦截，提高一次连通率 |
| D7 | 不引入 `esp_wifi_set_ps`、静态 IP、DNS 自定义 | 保持最小实现 |

## 五、验证步骤

1. `idf.py set-target esp32s3`（如已设置可跳过）→ `idf.py build`，确认 `components/BSP/WIFI_Device/WIFI_Device.c` 参与编译且无 error / 无新增 warning
2. 静态检查：`WIFI_Device.h` 宏与函数声明、`.c` 中函数签名一一对应；无重复定义、无未使用变量
3. 运行时验证（用户自行执行）：
   - 修改 `WIFI_SSID` / `WIFI_PASSWORD` 为真实账号
   - 在 `app_main()` 中调用 `wifi_init();` 后 `wifi_wait_connected(15000);`
   - `idf.py -p <PORT> flash monitor`，预期串口日志：`wifi_sta: connecting to "xxx"` → `wifi_sta: got ip: 192.168.x.x`
   - 关闭路由器/断开后观察重连日志，超过 5 次后出现失败提示
