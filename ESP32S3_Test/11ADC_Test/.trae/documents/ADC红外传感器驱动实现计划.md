# IRSensor_Device ADC 电压采集驱动实现计划

## 1. 目标

在 BSP 组件中实现红外传感器（模拟输出）的 ADC 采集驱动，仅涉及：

- [IRSensor_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/IRSensor_Device/IRSensor_Device.h)
- [IRSensor_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/IRSensor_Device/IRSensor_Device.c)
- [CMakeLists.txt](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/CMakeLists.txt)（编译所必需，否则新目录不会被编译）

不修改 [main.c](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/main/main.c)（本次任务只要求驱动层）。

## 2. 现状分析

- 工程为 ESP-IDF v5.5.6（`IDF_PATH=D:\ESP-IDF\v5.5.6\esp-idf`），目标 `esp32s3`，12 位 ADC、支持 curve fitting 校准（sdkconfig 中 `CONFIG_SOC_ADC_CALIBRATION_V1_SUPPORTED=y`）。
- 已有驱动的编码约定（参考 [MPU6050_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/09I2c_Test/components/BSP/MPU6050_Device/MPU6050_Device.c)）：
  - 头文件用 `__XXX_DEVICE__` 形式宏做守卫，宏常量集中在头文件；
  - `.c` 中定义 `static const char *TAG`，句柄用 `static xxx s_xxx_handle`；
  - 句柄/通道创建用 `ESP_ERROR_CHECK`，读操作返回 `esp_err_t`，失败用 `ESP_LOGE(TAG, "...: %s", esp_err_to_name(ret))`；
  - 参数判空返回 `ESP_ERR_INVALID_ARG`；注释用中文。
- 当前 [IRSensor_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/IRSensor_Device/IRSensor_Device.h) 已声明 `IRSensor_Device_Init(void)` 和 `IRSensor_Device_Read(uint16_t *value)`，[IRSensor_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/IRSensor_Device/IRSensor_Device.c) 仅有一行 include，函数均未实现。
- 当前 [CMakeLists.txt](file:///d:/zhuomian/32project/ESP32S3_Test/11ADC_Test/components/BSP/CMakeLists.txt) 的 `src_dirs` / `include_dirs` 未包含 `IRSensor_Device`，`requires` 中没有 `esp_adc`。

## 3. 已确认的设计决策

| 项目 | 决策 |
| --- | --- |
| 引脚 | GPIO1 = ADC1_CH0（`ADC_CHANNEL_0`） |
| 接口语义 | `IRSensor_Device_Read()` 返回 0~4095 原始码值；新增 `IRSensor_Device_ReadVoltage(uint16_t *mv)` 返回校准后的毫伏值 |
| 采样方式 | `adc_oneshot` 单次触发，内部连续采 `IRSENSOR_ADC_SAMPLE_NUM`（8）次取平均 |
| 衰减/位宽 | `ADC_ATTEN_DB_12`（约 0~3.1V）+ `ADC_BITWIDTH_12` |
| 校准 | curve fitting 方案；校准创建失败时仅打印警告，`Init` 仍返回 `ESP_OK`，`ReadVoltage` 返回 `ESP_ERR_NOT_SUPPORTED` |
| 超时/去初始化 | 不实现 deinit、不做多通道抽象（YAGNI） |

## 4. 具体改动

### 4.1 IRSensor_Device.h

追加头文件依赖与宏，保留现有守卫名 `__IR_SENSOR_DEVICE_H__` 与两个函数原型：

```c
#ifndef __IR_SENSOR_DEVICE_H__
#define __IR_SENSOR_DEVICE_H__

#include <stdint.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#define IRSENSOR_ADC_UNIT           ADC_UNIT_1
#define IRSENSOR_ADC_CHANNEL        ADC_CHANNEL_0      /* ESP32-S3: CH0 = GPIO1 */
#define IRSENSOR_ADC_GPIO_PIN       GPIO_NUM_1
#define IRSENSOR_ADC_ATTEN          ADC_ATTEN_DB_12    /* 量程约 0~3.1V */
#define IRSENSOR_ADC_BITWIDTH       ADC_BITWIDTH_12
#define IRSENSOR_ADC_SAMPLE_NUM     8                  /* 单次读取的采样次数（取平均） */

esp_err_t IRSensor_Device_Init(void);
esp_err_t IRSensor_Device_Read(uint16_t *value);          /* 原始码值 0~4095 */
esp_err_t IRSensor_Device_ReadVoltage(uint16_t *mv);      /* 校准后电压，单位 mV */

#endif
```

### 4.2 IRSensor_Device.c

结构（约 100 行，风格对齐 MPU6050 驱动）：

1. 文件级静态量：`TAG`、`s_adc_handle`、`s_cali_handle`、`s_cali_enabled`。
2. `static esp_err_t IRSensor_Device_ReadRaw(uint16_t *raw)`
   - 判空 → `ESP_ERR_INVALID_ARG`；
   - `for` 循环 `IRSENSOR_ADC_SAMPLE_NUM` 次调用 `adc_oneshot_read(s_adc_handle, IRSENSOR_ADC_CHANNEL, &val)`，`uint32_t` 累加，任一失败立即返回该错误；
   - `*raw = (uint16_t)(sum / IRSENSOR_ADC_SAMPLE_NUM)`。
3. `esp_err_t IRSensor_Device_Init(void)`
   - `adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = IRSENSOR_ADC_UNIT, .clk_src = ADC_RTC_CLK_SRC_DEFAULT, .ulp_mode = ADC_ULP_MODE_DISABLE };` → `ESP_ERROR_CHECK(adc_oneshot_new_unit(...))`；
   - `adc_oneshot_chan_cfg_t chan_cfg = { .atten = IRSENSOR_ADC_ATTEN, .bitwidth = IRSENSOR_ADC_BITWIDTH };` → `ESP_ERROR_CHECK(adc_oneshot_config_channel(...))`；
   - 校准：`adc_cali_curve_fitting_config_t cali_cfg = { .unit_id = IRSENSOR_ADC_UNIT, .atten = IRSENSOR_ADC_ATTEN, .bitwidth = IRSENSOR_ADC_BITWIDTH };`；`adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle)` 成功则 `s_cali_enabled = true`，失败则 `ESP_LOGW` 并置 `false`（整段用 `#if SOC_ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED` 包裹，宏从 `soc/soc_caps.h` 获取）；
   - 末尾 `ESP_LOGI(TAG, "IR sensor ADC initialized, GPIO%d, CH%d, atten %d dB", ...)` 并 `return ESP_OK`。
4. `esp_err_t IRSensor_Device_Read(uint16_t *value)`：直接转调 `IRSensor_Device_ReadRaw`。
5. `esp_err_t IRSensor_Device_ReadVoltage(uint16_t *mv)`
   - 判空 → `ESP_ERR_INVALID_ARG`；`!s_cali_enabled` → `ESP_ERR_NOT_SUPPORTED`；
   - 先取平均原始值，再 `adc_cali_raw_to_voltage(s_cali_handle, raw, &voltage)`，成功则 `*mv = (uint16_t)voltage`。

### 4.3 CMakeLists.txt（BSP）

- `src_dirs` 与 `include_dirs` 各追加 `IRSensor_Device`；
- `requires` 追加 `esp_adc`（IDF 5.x 的 ADC 驱动组件），保留 `driver`、`led_strip`。

## 5. 假设与风险

- 硬件上红外传感器模拟输出确实接 GPIO1，且供电为 3.3V（12dB 衰减量程足够，勿超过约 3.1V，否则读数饱和）。
- `GPIO_NUM_1` 与 `ADC_CHANNEL_0` 的组合在 ESP32-S3 上有效（CH0~CH9 对应 GPIO1~GPIO10）；若实际接线变化，只需改头文件里的两个宏。
- 12dB 衰减下校准最大量程约 3100mV，属 ESP32-S3 硬件特性，非驱动缺陷。
- 未调用 `IRSensor_Device_Init()` 就调用读接口时 `adc_oneshot_read` 会返回错误，由调用方保证先初始化（与现有 `led_init`/`RGB_Init` 用法一致）。

## 6. 验证步骤

1. 编译：在 PowerShell 中导入 IDF 环境后执行 `idf.py build`（工程目录 `d:\zhuomian\32project\ESP32S3_Test\11ADC_Test`），确认无警告/错误，且 `IRSensor_Device.c` 出现在编译日志中。
2. 静态检查：确认 `IRSensor_Device.h` 中新加的宏与函数原型可被 `main.c` 所在组件（`REQUIRES BSP`）包含，无重复定义。
3. 功能验证（需用户自行接板，可选）：在 `app_main` 中临时调用 `IRSensor_Device_Init()` 后循环打印 `IRSensor_Device_Read()` 与 `IRSensor_Device_ReadVoltage()`，用万用表比对 mV 偏差在数十 mV 量级。
