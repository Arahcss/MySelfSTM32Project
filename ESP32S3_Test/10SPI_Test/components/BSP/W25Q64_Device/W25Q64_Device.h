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
