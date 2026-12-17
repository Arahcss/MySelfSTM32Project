# W25Q64 硬件 SPI 读写功能实现计划

## Summary

在 `components/BSP/W25Q64_Device/` 下两个**当前为空**的文件中实现 W25Q64（8MB SPI NOR Flash）驱动：

- 总线：ESP-IDF 新版 `driver/spi_master.h`（`esp_driver_spi`），主机 `SPI2_HOST`，模式 0，10 MHz。
- 引脚：SCK = GPIO12，MOSI = GPIO11，MISO = GPIO13，CS = GPIO10（已确认避开 BOOT=0、LED=1、I2C=4/5、RGB=48、UART=43/44，以及 Octal PSRAM 占用的 GPIO26~37）。
- 对外接口：`W25Q64_Init` / `W25Q64_ReadID` / `W25Q64_ReadData` / `W25Q64_PageWrite` / `W25Q64_WriteData` / `W25Q64_EraseSector` / `W25Q64_EraseChip` / `W25Q64_WaitIdle`，全部返回 `esp_err_t`。
- 只改这两个文件，不改 `main.c`、不改 CMake（按用户要求；CMake 侧前提见 Assumptions）。

## Current State Analysis

| 项目 | 现状 |
| --- | --- |
| `components/BSP/W25Q64_Device/W25Q64_Device.h` | 空文件 |
| `components/BSP/W25Q64_Device/W25Q64_Device.c` | 空文件 |
| 同目录参考实现 `09I2c_Test/components/BSP/MPU6050_Device/` | 已确立本项目规范：`#ifndef __XXX_DEVICE__` 守卫、引脚/寄存器宏全放头文件、`static const char *TAG`、`static` 句柄（`s_bus_handle`/`s_dev_handle`）、统一 `esp_err_t` 返回 + `esp_err_to_name()` 日志、`ESP_ERROR_CHECK` 只在 `main.c` 使用 |
| `components/BSP/CMakeLists.txt` | `src_dirs`/`include_dirs` 目前只有 LED/Key/RGB；`REQUIRES driver` 已足够（IDF 5.5 的 `driver` 组件 `REQUIRES ... esp_driver_spi`，见 `esp-idf/components/driver/CMakeLists.txt`），**无需新增依赖**，只需要把 `W25Q64_Device` 加进 `src_dirs`/`include_dirs` |
| IDF 版本 | v5.5.6（`sdkconfig` 中 `CONFIG_IDF_TARGET="esp32s3"`、`CONFIG_SPIRAM_MODE_OCT=y`） |

已核对 IDF 5.5.6 头文件，确认可用：

- `spi_bus_initialize()` / `spi_bus_add_device()` / `spi_device_polling_transmit()` / `spi_bus_remove_device()` / `spi_bus_free()`。
- `SPI_TRANS_VARIABLE_CMD`、`SPI_TRANS_VARIABLE_ADDR` 与 `spi_transaction_ext_t.command_bits/address_bits`（`spi_master.h:113-166`）——用它可以把「1 字节指令 + 24 位地址 + 数据」放进**一次** CS 有效的传输，避免手工拼 `tx_buffer` 和二次拷贝。
- `check_trans_valid()`（`src/gpspi/spi_master.c:1145`）允许 `length == 0` 且 `tx_buffer == NULL`（纯指令事务，如 0x06、0x20、0xC7 合法）；全双工下 `rxlength` 自动等于 `length`，因此「只收」和「只发」两种事务都合法。

## Proposed Changes

### 1. `components/BSP/W25Q64_Device/W25Q64_Device.h`（新建内容，覆盖空文件）

包含：引脚/主机/频率宏、容量参数、JEDEC ID、指令表、状态位、超时宏，以及 8 个 API 声明 + 语义注释。

```c
#ifndef __W25Q64_DEVICE__
#define __W25Q64_DEVICE__

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

/* SPI 主机与引脚（CS 由 SPI 外设自动控制，代码中无需手动拉高拉低） */
#define W25Q64_SPI_HOST             SPI2_HOST
#define W25Q64_SCK_PIN              GPIO_NUM_12
#define W25Q64_MOSI_PIN             GPIO_NUM_11
#define W25Q64_MISO_PIN             GPIO_NUM_13
#define W25Q64_CS_PIN               GPIO_NUM_10
#define W25Q64_SPI_FREQ_HZ          (10 * 1000 * 1000)

/* 芯片容量参数 */
#define W25Q64_PAGE_SIZE            256
#define W25Q64_SECTOR_SIZE          4096
#define W25Q64_TOTAL_SIZE           (8 * 1024 * 1024)

/* JEDEC ID：Winbond(0xEF) + 类型(0x40) + 容量(0x17，即 64Mbit) */
#define W25Q64_JEDEC_ID             0xEF4017

/* 指令集 */
#define W25Q64_CMD_WRITE_ENABLE     0x06
#define W25Q64_CMD_READ_STATUS1     0x05
#define W25Q64_CMD_READ_DATA        0x03
#define W25Q64_CMD_PAGE_PROGRAM     0x02
#define W25Q64_CMD_SECTOR_ERASE     0x20
#define W25Q64_CMD_CHIP_ERASE       0xC7
#define W25Q64_CMD_READ_JEDEC_ID    0x9F

/* 状态寄存器 1 的位定义 */
#define W25Q64_STATUS_BUSY          (1 << 0)
#define W25Q64_STATUS_WEL           (1 << 1)

/* 超时（毫秒）：页编程最大 3ms，扇区擦除最大 400ms，整片擦除最大 100s */
#define W25Q64_PAGE_PROGRAM_TIMEOUT_MS  100
#define W25Q64_SECTOR_ERASE_TIMEOUT_MS  1000
#define W25Q64_CHIP_ERASE_TIMEOUT_MS    120000

esp_err_t W25Q64_Init(void);
esp_err_t W25Q64_ReadID(uint32_t *id);

/* 轮询状态寄存器 BUSY 位直到空闲，超时返回 ESP_ERR_TIMEOUT */
esp_err_t W25Q64_WaitIdle(uint32_t timeout_ms);

/* 任意长度读取，内部按扇区（4KB）分块，可跨扇区 */
esp_err_t W25Q64_ReadData(uint32_t addr, void *buf, size_t len);

/* 页内编程：len <= 256 且不跨页，不擦除，适合配合 EraseSector 使用 */
esp_err_t W25Q64_PageWrite(uint32_t addr, const void *buf, size_t len);

/* 覆盖写：自动擦除覆盖到的所有扇区后再按页写入（同扇区其它数据会被清除） */
esp_err_t W25Q64_WriteData(uint32_t addr, const void *buf, size_t len);

/* 扇区擦除（4KB），addr 落在目标扇区内即可，低 12 位被忽略 */
esp_err_t W25Q64_EraseSector(uint32_t addr);

/* 整片擦除（8MB），阻塞直到完成或超时 */
esp_err_t W25Q64_EraseChip(void);

#endif
```

### 2. `components/BSP/W25Q64_Device/W25Q64_Device.c`（新建内容，覆盖空文件）

结构：`static spi_device_handle_t s_spi_dev` 句柄 + 4 个内部静态收发助手（纯指令、纯读、24 位地址收发、读状态寄存器、写使能）+ 8 个公开 API。超时用 FreeRTOS tick 差值实现（不引入 `esp_timer` 依赖）。

```c
#include "W25Q64_Device.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "w25q64";

static spi_device_handle_t s_spi_dev = NULL;

/* 只发 1 字节指令，无地址无数据（写使能、整片擦除） */
static esp_err_t W25Q64_SendCmd(uint8_t cmd)
{
    spi_transaction_ext_t trans = {0};

    trans.base.flags     = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
    trans.command_bits   = 8;
    trans.address_bits   = 0;
    trans.base.cmd       = cmd;
    trans.base.length    = 0;

    return spi_device_polling_transmit(s_spi_dev, &trans.base);
}

/* 发 1 字节指令后读回 len 字节（JEDEC ID、状态寄存器） */
static esp_err_t W25Q64_ReadCmdData(uint8_t cmd, uint8_t *rx_buf, size_t len)
{
    spi_transaction_ext_t trans = {0};

    trans.base.flags     = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
    trans.command_bits   = 8;
    trans.address_bits   = 0;
    trans.base.cmd       = cmd;
    trans.base.length    = len * 8;
    trans.base.rx_buffer = rx_buf;

    return spi_device_polling_transmit(s_spi_dev, &trans.base);
}

/* 1 字节指令 + 24 位地址 + 数据阶段，一次传输内完成（tx_buf / rx_buf 可为 NULL） */
static esp_err_t W25Q64_AddrTrans(uint8_t cmd, uint32_t addr, const void *tx_buf, void *rx_buf, size_t len)
{
    spi_transaction_ext_t trans = {0};

    trans.base.flags     = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
    trans.command_bits   = 8;
    trans.address_bits   = 24;
    trans.base.cmd       = cmd;
    trans.base.addr      = addr;
    trans.base.length    = len * 8;
    trans.base.tx_buffer = tx_buf;
    trans.base.rx_buffer = rx_buf;

    return spi_device_polling_transmit(s_spi_dev, &trans.base);
}

static esp_err_t W25Q64_ReadStatus(uint8_t *status)
{
    return W25Q64_ReadCmdData(W25Q64_CMD_READ_STATUS1, status, 1);
}

/* 写使能并回读 WEL 位确认生效 */
static esp_err_t W25Q64_WriteEnable(void)
{
    esp_err_t ret;
    uint8_t status = 0;

    ret = W25Q64_SendCmd(W25Q64_CMD_WRITE_ENABLE);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_ReadStatus(&status);
    if (ret != ESP_OK)
    {
        return ret;
    }

    return (status & W25Q64_STATUS_WEL) ? ESP_OK : ESP_FAIL;
}

esp_err_t W25Q64_Init(void)
{
    esp_err_t ret;
    uint32_t id = 0;

    /* 重复调用直接返回，避免 SPI 总线被重复注册 */
    if (s_spi_dev != NULL)
    {
        return ESP_OK;
    }

    spi_bus_config_t bus_cfg = {
        .mosi_io_num     = W25Q64_MOSI_PIN,
        .miso_io_num     = W25Q64_MISO_PIN,
        .sclk_io_num     = W25Q64_SCK_PIN,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = W25Q64_SECTOR_SIZE,
    };

    ret = spi_bus_initialize(W25Q64_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    spi_device_interface_config_t dev_cfg = {
        .command_bits   = 8,
        .address_bits   = 24,
        .mode           = 0,                        /* W25Q64 支持模式 0 / 3 */
        .clock_speed_hz = W25Q64_SPI_FREQ_HZ,
        .spics_io_num   = W25Q64_CS_PIN,
        .queue_size     = 1,
    };

    ret = spi_bus_add_device(W25Q64_SPI_HOST, &dev_cfg, &s_spi_dev);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "add SPI device failed: %s", esp_err_to_name(ret));
        spi_bus_free(W25Q64_SPI_HOST);
        return ret;
    }

    ret = W25Q64_ReadID(&id);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "read JEDEC ID failed: %s", esp_err_to_name(ret));
        spi_bus_remove_device(s_spi_dev);
        s_spi_dev = NULL;
        spi_bus_free(W25Q64_SPI_HOST);
        return ret;
    }

    if (id != W25Q64_JEDEC_ID)
    {
        ESP_LOGE(TAG, "unexpected JEDEC ID: 0x%06X", (unsigned int)id);
        spi_bus_remove_device(s_spi_dev);
        s_spi_dev = NULL;
        spi_bus_free(W25Q64_SPI_HOST);
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "W25Q64 initialized, ID=0x%06X, SCK=GPIO%d, MOSI=GPIO%d, MISO=GPIO%d, CS=GPIO%d",
             (unsigned int)id, (int)W25Q64_SCK_PIN, (int)W25Q64_MOSI_PIN,
             (int)W25Q64_MISO_PIN, (int)W25Q64_CS_PIN);

    return ESP_OK;
}

esp_err_t W25Q64_ReadID(uint32_t *id)
{
    esp_err_t ret;
    uint8_t buf[3] = {0};

    if (id == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    ret = W25Q64_ReadCmdData(W25Q64_CMD_READ_JEDEC_ID, buf, sizeof(buf));
    if (ret != ESP_OK)
    {
        return ret;
    }

    *id = ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];

    return ESP_OK;
}

esp_err_t W25Q64_WaitIdle(uint32_t timeout_ms)
{
    esp_err_t ret;
    uint8_t status = 0;
    TickType_t start;
    uint32_t elapsed_ms;

    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    start = xTaskGetTickCount();

    while (1)
    {
        ret = W25Q64_ReadStatus(&status);
        if (ret != ESP_OK)
        {
            return ret;
        }

        if ((status & W25Q64_STATUS_BUSY) == 0)
        {
            return ESP_OK;
        }

        vTaskDelay(1);      /* 让出 CPU，同时作为轮询节拍 */
        elapsed_ms = (uint32_t)(xTaskGetTickCount() - start) * portTICK_PERIOD_MS;
        if (elapsed_ms >= timeout_ms)
        {
            ESP_LOGE(TAG, "wait idle timeout after %u ms", (unsigned int)elapsed_ms);
            return ESP_ERR_TIMEOUT;
        }
    }
}

esp_err_t W25Q64_ReadData(uint32_t addr, void *buf, size_t len)
{
    esp_err_t ret;
    uint8_t *dst = (uint8_t *)buf;
    size_t chunk;

    if (buf == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (len == 0)
    {
        return ESP_OK;
    }
    if (addr >= W25Q64_TOTAL_SIZE || len > W25Q64_TOTAL_SIZE - addr)
    {
        return ESP_ERR_INVALID_ARG;
    }

    ret = W25Q64_WaitIdle(W25Q64_SECTOR_ERASE_TIMEOUT_MS);
    if (ret != ESP_OK)
    {
        return ret;
    }

    while (len > 0)     /* 单次传输受 max_transfer_sz 限制，按扇区大小分块 */
    {
        chunk = (len > W25Q64_SECTOR_SIZE) ? W25Q64_SECTOR_SIZE : len;

        ret = W25Q64_AddrTrans(W25Q64_CMD_READ_DATA, addr, NULL, dst, chunk);
        if (ret != ESP_OK)
        {
            return ret;
        }

        addr += (uint32_t)chunk;
        dst  += chunk;
        len  -= chunk;
    }

    return ESP_OK;
}

esp_err_t W25Q64_PageWrite(uint32_t addr, const void *buf, size_t len)
{
    esp_err_t ret;

    if (buf == NULL || len == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (len > W25Q64_PAGE_SIZE || addr >= W25Q64_TOTAL_SIZE)
    {
        return ESP_ERR_INVALID_ARG;
    }
    /* 页编程不能跨页，否则超出部分会回卷到本页开头覆盖前面的数据 */
    if ((addr % W25Q64_PAGE_SIZE) + len > W25Q64_PAGE_SIZE)
    {
        return ESP_ERR_INVALID_ARG;
    }

    ret = W25Q64_WaitIdle(W25Q64_SECTOR_ERASE_TIMEOUT_MS);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_WriteEnable();
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_AddrTrans(W25Q64_CMD_PAGE_PROGRAM, addr, buf, NULL, len);
    if (ret != ESP_OK)
    {
        return ret;
    }

    return W25Q64_WaitIdle(W25Q64_PAGE_PROGRAM_TIMEOUT_MS);
}

esp_err_t W25Q64_WriteData(uint32_t addr, const void *buf, size_t len)
{
    esp_err_t ret;
    const uint8_t *src = (const uint8_t *)buf;
    size_t chunk;
    uint32_t sector_addr;
    uint32_t end_addr;

    if (buf == NULL || len == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (addr >= W25Q64_TOTAL_SIZE || len > W25Q64_TOTAL_SIZE - addr)
    {
        return ESP_ERR_INVALID_ARG;
    }

    end_addr = addr + (uint32_t)len;

    /* 先擦除本次写入覆盖到的所有扇区（覆盖写语义） */
    sector_addr = addr;
    while (sector_addr < end_addr)
    {
        ret = W25Q64_EraseSector(sector_addr);
        if (ret != ESP_OK)
        {
            return ret;
        }

        sector_addr = ((sector_addr / W25Q64_SECTOR_SIZE) + 1) * W25Q64_SECTOR_SIZE;
    }

    /* 再按页边界切分写入，每页最多 256 字节 */
    while (len > 0)
    {
        chunk = W25Q64_PAGE_SIZE - (addr % W25Q64_PAGE_SIZE);
        if (chunk > len)
        {
            chunk = len;
        }

        ret = W25Q64_PageWrite(addr, src, chunk);
        if (ret != ESP_OK)
        {
            return ret;
        }

        addr += (uint32_t)chunk;
        src  += chunk;
        len  -= chunk;
    }

    return ESP_OK;
}

esp_err_t W25Q64_EraseSector(uint32_t addr)
{
    esp_err_t ret;

    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (addr >= W25Q64_TOTAL_SIZE)
    {
        return ESP_ERR_INVALID_ARG;
    }

    ret = W25Q64_WaitIdle(W25Q64_SECTOR_ERASE_TIMEOUT_MS);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_WriteEnable();
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_AddrTrans(W25Q64_CMD_SECTOR_ERASE, addr, NULL, NULL, 0);
    if (ret != ESP_OK)
    {
        return ret;
    }

    return W25Q64_WaitIdle(W25Q64_SECTOR_ERASE_TIMEOUT_MS);
}

esp_err_t W25Q64_EraseChip(void)
{
    esp_err_t ret;

    if (s_spi_dev == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    ret = W25Q64_WaitIdle(W25Q64_CHIP_ERASE_TIMEOUT_MS);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_WriteEnable();
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = W25Q64_SendCmd(W25Q64_CMD_CHIP_ERASE);
    if (ret != ESP_OK)
    {
        return ret;
    }

    return W25Q64_WaitIdle(W25Q64_CHIP_ERASE_TIMEOUT_MS);
}
```

## Assumptions & Decisions

- **只改这两个文件**（用户明确要求）：不动 `main.c`、不动 `components/BSP/CMakeLists.txt`。
- **CMake 前提**：BSP 的 `src_dirs` / `include_dirs` 必须包含 `W25Q64_Device`，否则这两个文件不参与编译。用户表示已配置，但磁盘上当前内容尚未包含，实现后按 Verification 第 1 步确认。`REQUIRES driver` 已能间接拿到 `esp_driver_spi` 的头文件，不需要额外加 `esp_driver_spi`。
- **硬件 SPI 而非软件模拟**（用户选择）：`SPI2_HOST`，`mode = 0`，10 MHz（先用保守速率，接线短、读 ID 通过后可只在头文件改 `W25Q64_SPI_FREQ_HZ` 提速）。
- **引脚**（用户选择）：SCK=GPIO12、MOSI=GPIO11、MISO=GPIO13、CS=GPIO10。CS 交给 SPI 外设的 `spics_io_num` 自动控制，代码中不做手动 GPIO 翻转。
- **事务组织**：用 `spi_transaction_ext_t` 的变长 `command_bits = 8` / `address_bits = 24`（或 0），把「指令 + 地址 + 数据」放进一次 CS 有效的传输；避免整片 4KB 的 `tx_buffer`/`rx_buffer` 中转缓冲与 `memcpy`。已核对 IDF 5.5.6 允许 `length == 0` 且 `tx_buffer == NULL` 的纯指令事务。
- **写入语义**：提供两套 API —— `W25Q64_PageWrite`（不擦除，需先擦）与 `W25Q64_WriteData`（自动擦除覆盖扇区后再写，覆盖写语义，同扇区其它数据会清零）。这样既能做整块数据落盘，也能做「擦一扇区 + 多页写」的精细控制。
- **读取分块**：`W25Q64_ReadData` 内部按 4KB 分块，因为 `max_transfer_sz = W25Q64_SECTOR_SIZE`，避免单次传输超限返回 `ESP_ERR_INVALID_ARG`。
- **超时**：用 FreeRTOS tick 差值（`xTaskGetTickCount()`）判断，避免为 `esp_timer.h` 而在 CMake 里加 `esp_timer` 依赖；`vTaskDelay(1)` 作为轮询节拍。
- **错误风格**：与 `MPU6050_Device` 一致，函数返回 `esp_err_t`，参数/状态错误用 `ESP_ERR_INVALID_ARG` / `ESP_ERR_INVALID_STATE`，ID 不符用 `ESP_ERR_NOT_FOUND`，超时用 `ESP_ERR_TIMEOUT`；不使用 `ESP_ERROR_CHECK`（由调用者决定）。
- **初始化失败清理**：`W25Q64_Init` 在加设备或读 ID 失败时移除设备并 `spi_bus_free`，保证状态可重试；重复调用直接返回 `ESP_OK`。

## Verification

1. 检查 CMake 生效：`components/BSP/CMakeLists.txt` 的 `src_dirs`/`include_dirs` 均含 `W25Q64_Device`（按用户要求本次不改此文件，仅确认）。
2. 编译：在 ESP-IDF v5.5.6 环境执行 `idf.py build`，要求 `W25Q64_Device.c` 编译零错误、零新增 warning（重点核对 `spi_transaction_ext_t` 字段名、`SPI_DMA_CH_AUTO`、`portTICK_PERIOD_MS` 可用）。
3. 静态检查：`build/compile_commands.json` 中出现 `components/BSP/W25Q64_Device/W25Q64_Device.c` 条目，且包含 `esp_driver_spi/include`。
4. 硬件验证（用户自行接线后）：调用 `W25Q64_Init()` 应打印 `W25Q64 initialized, ID=0xEF4017`；随后 `W25Q64_WriteData` → `W25Q64_ReadData` 回读内容一致，`W25Q64_EraseSector` 后回读全 `0xFF`。
