#include "ESPTIM_Device.h"
#include "RGB_Device.h"

void esptim_init(uint64_t tps)
{
    esp_timer_handle_t timer_handle = NULL;

    esp_timer_create_args_t tim_periodic_arg = {
        .callback = esptim_callback,
        .arg = NULL,
    };

    esp_timer_create(&tim_periodic_arg, &timer_handle);

    esp_timer_start_periodic(timer_handle,tps);
}

void esptim_callback(void *arg)
{
    RGB_Toggle();
}
