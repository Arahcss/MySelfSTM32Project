#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "UART_Device.h"


void app_main(void)
{
    uint8_t len = 0;
    uint16_t times = 0;
    unsigned char data[RX_BUF_SIZE] = {0};

    led_init();
    RGB_Init();
    UART_Init(115200);

    while(1)
    {
        uart_get_buffered_data_len(USART_UX,(size_t*)&len);

        if(len > 0)
        {
            memset(data,0,RX_BUF_SIZE);
            printf("发送消息为：\n");
            uart_read_bytes(USART_UX,data,len,100);
            uart_write_bytes(USART_UX,(const char*)data,strlen((const char*)data));
        }
        else 
        {
            times++;
            if(times % 5000 ==0)
            {
                printf("\nESP32S3_Test\n");
            }
            if(times % 200 ==0)
            {
                printf("\nSend Message\n");
            }
            if(times % 50 ==0)
            {
                RGB_Toggle();
            }
            vTaskDelay(10);
        }
        
    }   
}
