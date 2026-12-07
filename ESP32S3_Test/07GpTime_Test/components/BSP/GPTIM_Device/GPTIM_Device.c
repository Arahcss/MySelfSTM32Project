#include "GPTIM_Device.h"

void timg_init(timeg_config_t *timg_config)
{
    uint32_t clk_src_hz = 0;
    timer_config_t timer_config = {0};
    
    esp_clk_tree_get_freq_hz(timg_config->clk_src, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &clk_src_hz);

    
}
