#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "W25Q64_Device.h"

static const char *TAG = "app_main";

#define W25Q64_TEST_ADDR    0x000000    /* 测试起始地址：0 号扇区首地址 */
#define W25Q64_TEST_LEN     512         /* 512 字节，跨 2 个页（256 字节/页），验证分页写入 */

/* W25Q64 读写自测：写入 -> 回读比对 -> 擦除 -> 校验全 0xFF */
static void W25Q64_Test(void)
{
    uint8_t  write_buf[W25Q64_TEST_LEN];
    uint8_t  read_buf[W25Q64_TEST_LEN];
    uint32_t id = 0;
    esp_err_t ret;
    size_t i;
    uint8_t erased = 1;

    ESP_ERROR_CHECK(W25Q64_ReadID(&id));
    ESP_LOGI(TAG, "W25Q64 JEDEC ID: 0x%06X", (unsigned int)id);

    /* 构造测试数据：0~255 循环递增，便于直接看回读内容 */
    for (i = 0; i < sizeof(write_buf); i++)
    {
        write_buf[i] = (uint8_t)(i & 0xFF);
    }

    ret = W25Q64_WriteData(W25Q64_TEST_ADDR, write_buf, sizeof(write_buf));
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "write failed: %s", esp_err_to_name(ret));
        return;
    }

    memset(read_buf, 0, sizeof(read_buf));
    ret = W25Q64_ReadData(W25Q64_TEST_ADDR, read_buf, sizeof(read_buf));
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "read failed: %s", esp_err_to_name(ret));
        return;
    }

    if (memcmp(write_buf, read_buf, sizeof(write_buf)) == 0)
    {
        ESP_LOGI(TAG, "read/write test PASS: %d bytes @ 0x%06X",
                 (int)sizeof(write_buf), W25Q64_TEST_ADDR);
    }
    else
    {
        ESP_LOGE(TAG, "read/write test FAIL: %d bytes @ 0x%06X",
                 (int)sizeof(write_buf), W25Q64_TEST_ADDR);
        ESP_LOGW(TAG, "write[0..15]: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                 write_buf[0], write_buf[1], write_buf[2], write_buf[3],
                 write_buf[4], write_buf[5], write_buf[6], write_buf[7],
                 write_buf[8], write_buf[9], write_buf[10], write_buf[11],
                 write_buf[12], write_buf[13], write_buf[14], write_buf[15]);
        ESP_LOGW(TAG, "read [0..15]: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                 read_buf[0], read_buf[1], read_buf[2], read_buf[3],
                 read_buf[4], read_buf[5], read_buf[6], read_buf[7],
                 read_buf[8], read_buf[9], read_buf[10], read_buf[11],
                 read_buf[12], read_buf[13], read_buf[14], read_buf[15]);
    }

    /* 擦除验证：扇区擦除后数据应全部为 0xFF */
    ret = W25Q64_EraseSector(W25Q64_TEST_ADDR);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "sector erase failed: %s", esp_err_to_name(ret));
        return;
    }

    memset(read_buf, 0, sizeof(read_buf));
    ret = W25Q64_ReadData(W25Q64_TEST_ADDR, read_buf, sizeof(read_buf));
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "read after erase failed: %s", esp_err_to_name(ret));
        return;
    }

    for (i = 0; i < sizeof(read_buf); i++)
    {
        if (read_buf[i] != 0xFF)
        {
            erased = 0;
            break;
        }
    }

    if (erased)
    {
        ESP_LOGI(TAG, "erase test PASS: %d bytes @ 0x%06X are 0xFF",
                 (int)sizeof(read_buf), W25Q64_TEST_ADDR);
    }
    else
    {
        ESP_LOGE(TAG, "erase test FAIL: first non-0xFF byte at offset %d is 0x%02X",
                 (int)i, read_buf[i]);
    }
}

void app_main(void)
{
    uint8_t key;

    led_init();
    key_init();
    RGB_Init();

    ESP_ERROR_CHECK(W25Q64_Init());
    W25Q64_Test();

    while(1)
    {
        key =   KeyScan(0);

        switch(key)
        {
            case BOOT_PRES:
            {
                RGB_Toggle();
                break;
            }   
            default:
                break;
        }
        vTaskDelay(10);
    }
}
