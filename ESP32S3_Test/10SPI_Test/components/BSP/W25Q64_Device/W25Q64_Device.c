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
