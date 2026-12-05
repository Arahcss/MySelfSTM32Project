#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "Led_Device.h"
#include "Key_Device.h"
#include "RGB_Device.h"
#include "ESPTIM_Device.h"

void app_main(void)
{
    RGB_Init();
    esptim_init(1000000);

}
