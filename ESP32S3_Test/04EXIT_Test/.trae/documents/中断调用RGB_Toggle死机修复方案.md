# 中断直接调用 RGB_Toggle 导致死机/卡住的修复方案

## 一、摘要

当前 `exit_gpio_isr_handler`（GPIO 中断上下文）直接调用 `RGB_Toggle()`，而 `RGB_Toggle()` 内部走 RMT 驱动的阻塞式接口（`rmt_transmit` + `rmt_tx_wait_all_done(-1)`）。在中断里执行阻塞/加锁的驱动调用属于非法操作，会触发断言失败或中断看门狗超时，表现为死机、卡住或重启。

修复方式（已与用户确认选型）：**中断只做任务通知（`vTaskNotifyGiveFromISR`），由 EXIT 模块内新建的专用任务完成 20ms 去抖 + 电平确认 + 调灯**。不修改 `main.c`，不修改 `RGB_Device`。

## 二、现状分析（已核对代码）

### 2.1 调用链

| 位置 | 行为 |
| --- | --- |
| [EXIT_Device.c#L3-L11](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/components/BSP/EXIT_Device/EXIT_Device.c#L3-L11) | ISR 里直接 `RGB_Toggle()` |
| [RGB_Device.c#L26-L42](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/components/BSP/RGB_Device/RGB_Device.c#L26-L42) | `RGB_Toggle()` = `led_strip_set_pixel()` + `led_strip_refresh()` |
| [led_strip_rmt_dev.c#L139-L151](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/managed_components/espressif__led_strip/src/led_strip_rmt_dev.c#L139-L151) | `refresh` = `led_strip_rmt_trans()` + `led_strip_rmt_wait_trans_done()` |
| [led_strip_rmt_dev.c#L40-L62](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/managed_components/espressif__led_strip/src/led_strip_rmt_dev.c#L40-L62) | `rmt_enable` / `rmt_transmit`（内部取互斥量、检查状态）/ `rmt_tx_wait_all_done(chan, -1)`（`-1` = 无限等待，会挂起当前任务） |

### 2.2 为什么会死机 / 卡住

1. `rmt_transmit()` 内部会对 RMT 通道加互斥锁；FreeRTOS 互斥量在中断中不可用，`xSemaphoreTake` 在 ISR 里被调用即触发断言。
2. `rmt_tx_wait_all_done(chan, -1)` 会阻塞等待发送完成信号量；ISR 中阻塞 → 无法让出 CPU、中断迟迟不返回。
3. 本工程 `sdkconfig`：`CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_ENABLE=y`（断言开启）、`CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT=y`、`CONFIG_ESP_TASK_WDT_EN=y` / `CONFIG_ESP_TASK_WDT_TIMEOUT_S=5`，因此断言失败或中断看门狗超时 → 打印 panic → 重启，即用户看到的"死机"。
4. 另外 `led_strip_set_pixel()` 内部用 `led_strip_trans_state_try_set()` 做临界区状态切换（[led_strip_rmt_dev.c#L64-L69](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/managed_components/espressif__led_strip/src/led_strip_rmt_dev.c#L64-L69)），在 ISR 中抢占任务侧 RMT 事务也会导致状态错乱（返回 `ESP_ERR_INVALID_STATE`，灯不亮或者状态卡死）。

结论：**任何包含 RMT/日志/阻塞调用的函数都不能在 GPIO ISR 里调用**，ISR 只能做"通知"。

### 2.3 附带问题（本次一并处理）

- 机械按键抖动：GPIO0 为下降沿触发，按键抖动会产生多次中断，若不去抖，一次按下会翻转多次。
- 长按持续低电平：仅靠边沿不够，需要在翻转后等待松手，保证"一次按下 = 一次翻转"。

## 三、修改方案

### 3.1 文件：[EXIT_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/components/BSP/EXIT_Device/EXIT_Device.c)（唯一需要改的源文件）

**改什么**：把"ISR 直接点灯"拆成"ISR 通知 + 任务处理"。

- 新增头文件：`freertos/FreeRTOS.h`、`freertos/task.h`、`esp_log.h`。
- 新增静态任务句柄 `static TaskHandle_t exit_task_handle = NULL;`。
- 新增去抖任务 `exit_task`：
  1. `ulTaskNotifyTake(pdTRUE, portMAX_DELAY)` 等待通知；
  2. `vTaskDelay(pdMS_TO_TICKS(20))` 去抖窗口；
  3. 若 `gpio_get_level(BOOT_INT_GPIO_PIN) == 0`（确认是一场真实按下）→ 调 `RGB_Toggle()`；
  4. 等待松手：`while (gpio_get_level(BOOT_INT_GPIO_PIN) == 0) vTaskDelay(pdMS_TO_TICKS(10));`；
  5. `ulTaskNotifyTake(pdTRUE, 0)` 清掉按压期间累积的通知，回到第 1 步。
- ISR 改为只做通知：

```c
static void IRAM_ATTR exit_gpio_isr_handler(void *arg)
{
    BaseType_t high_task_woken = pdFALSE;
    if (exit_task_handle != NULL) {
        vTaskNotifyGiveFromISR(exit_task_handle, &high_task_woken);
    }
    portYIELD_FROM_ISR(high_task_woken);
}
```

- `exit_init()` 顺序调整并补错误检查：`gpio_config()` → `gpio_install_isr_service(0)` → `xTaskCreate(exit_task, "exit_task", 3072, NULL, 5, &exit_task_handle)` → `gpio_isr_handler_add(BOOT_INT_GPIO_PIN, exit_gpio_isr_handler, NULL)`。**先建任务再挂中断**，避免中断先到而句柄为空。
- 删除原来无意义的 `uint32_t gpio_num = (uint32_t)arg;` 判断（单引脚）。

**为什么**：`vTaskNotifyGiveFromISR` 是纯中断安全接口，不阻塞、不加互斥量；所有 RMT 相关阻塞操作回归任务上下文，死机/卡住根因消除；20ms 去抖 + 松手等待保证一次按键一次翻转。

**参考实现（改后整文件）**：

```c
#include "EXIT_Device.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "exit";
static TaskHandle_t exit_task_handle = NULL;

static void exit_task(void *arg)
{
    while (1)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);          /* 等待中断通知 */

        vTaskDelay(pdMS_TO_TICKS(20));                    /* 20ms 去抖窗口 */

        if (gpio_get_level(BOOT_INT_GPIO_PIN) == 0)       /* 确认真实按下 */
        {
            RGB_Toggle();                                 /* 在任务上下文点灯 */

            while (gpio_get_level(BOOT_INT_GPIO_PIN) == 0)   /* 等待松手 */
            {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            ulTaskNotifyTake(pdTRUE, 0);                  /* 丢弃抖动累积的通知 */
        }
    }
}

static void IRAM_ATTR exit_gpio_isr_handler(void *arg)
{
    BaseType_t high_task_woken = pdFALSE;
    if (exit_task_handle != NULL)
    {
        vTaskNotifyGiveFromISR(exit_task_handle, &high_task_woken);
    }
    portYIELD_FROM_ISR(high_task_woken);
}

void exit_init(void)
{
    gpio_config_t gpio_init_struct;
    gpio_init_struct.intr_type      =   GPIO_INTR_NEGEDGE;
    gpio_init_struct.mode           =   GPIO_MODE_INPUT;
    gpio_init_struct.pull_down_en   =   GPIO_PULLDOWN_DISABLE;
    gpio_init_struct.pull_up_en     =   GPIO_PULLUP_ENABLE;
    gpio_init_struct.pin_bit_mask   =   1ull << BOOT_INT_GPIO_PIN;

    ESP_ERROR_CHECK(gpio_config(&gpio_init_struct));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    BaseType_t ret = xTaskCreate(exit_task, "exit_task", 3072, NULL, 5, &exit_task_handle);
    if (ret != pdPASS)
    {
        ESP_LOGE(TAG, "create exit_task failed");
        return;
    }

    ESP_ERROR_CHECK(gpio_isr_handler_add(BOOT_INT_GPIO_PIN, exit_gpio_isr_handler, NULL));
}
```

### 3.2 不改动的文件

- [EXIT_Device.h](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/components/BSP/EXIT_Device/EXIT_Device.h)：`void exit_init(void);` 与 `BOOT_INT_GPIO_PIN` 保持不变（注意：该文件头保护宏与 `Key_Device.h` 重名的问题属于另一张计划 [构建报错exit_init诊断与修复计划.md](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/.trae/documents/构建报错exit_init诊断与修复计划.md)，按需单独修）。
- [RGB_Device.c](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/components/BSP/RGB_Device/RGB_Device.c)：`RGB_Toggle()` 之后只在任务上下文被调用，无需加锁改造。
- [main.c](file:///d:/zhuomian/32project/ESP32S3_Test/04EXIT_Test/main/main.c)：`app_main` 结构不动。
- 所有 `CMakeLists.txt`：本改动不新增组件/依赖（`freertos` 由 IDF 自动提供，`driver`、`led_strip` 已在 BSP 的 `REQUIRES` 中）。

## 四、假设与决定

1. **任务栈 3072 字节**：`RGB_Toggle` 内部经由 `rmt_transmit`/`esp_log`，3072 足够（ESP-IDF RMT 示例通常 2048~4096）。
2. **任务优先级 5**：高于 `app_main` 默认 1，低于系统关键任务；因为任务大部分时间阻塞在通知上，不影响调度。
3. **去抖时间 20ms**：机械按键典型值；如手感偏慢可改为 10~30ms，纯参数调整。
4. **单次按下只翻转一次**：由"去抖 + 松手等待 + 丢弃累积通知"共同保证。
5. 不引入队列/信号量，使用任务通知（更轻量、无需额外内存），符合最小改动原则。
6. `gpio_install_isr_service(0)` 仍按现有写法在 `exit_init()` 中安装；`key_init()` 未安装 ISR 服务，不会重复安装报错。

## 五、验证步骤

1. `idf.py build` 通过（无新增告警/错误）。
2. `idf.py -p <COM> flash monitor` 观察启动日志无 `Guru Meditation`、无 `Interrupt wdt timeout`。
3. 功能验证：
   - 按一次 BOOT（GPIO0）→ 灯由灭变白亮；再按一次 → 熄灭。
   - 长按 2 秒 → 只翻转一次，松手后正常。
   - 连续快速按 10 次 → 翻转 10 次，每次无卡顿、无重启。
   - 全程串口无 panic / 断言信息。
4. 若仍出现重启，检查是否残留旧固件或指示灯接线（RGB 数据脚 `GPIO48`）。
