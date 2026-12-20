#include "IRSensor_Device.h"
#include "soc/soc_caps.h"

static const char *TAG = "ir_sensor";

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_cali_handle = NULL;
static bool s_cali_enabled = false;

/* 连续采样 IRSENSOR_ADC_SAMPLE_NUM 次并取平均，输出原始码值 */
static esp_err_t IRSensor_Device_ReadRaw(uint16_t *raw)
{
    esp_err_t ret;
    int val = 0;
    uint32_t sum = 0;

    if (raw == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    for (uint8_t i = 0; i < IRSENSOR_ADC_SAMPLE_NUM; i++)
    {
        ret = adc_oneshot_read(s_adc_handle, IRSENSOR_ADC_CHANNEL, &val);
        if (ret != ESP_OK)
        {
            ESP_LOGE(TAG, "adc read failed: %s", esp_err_to_name(ret));
            return ret;
        }
        sum += (uint32_t)val;
    }

    *raw = (uint16_t)(sum / IRSENSOR_ADC_SAMPLE_NUM);

    return ESP_OK;
}

esp_err_t IRSensor_Device_Init(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id  = IRSENSOR_ADC_UNIT,
        .clk_src  = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten    = IRSENSOR_ADC_ATTEN,
        .bitwidth = IRSENSOR_ADC_BITWIDTH,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_handle, IRSENSOR_ADC_CHANNEL, &chan_cfg));

#if SOC_ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = IRSENSOR_ADC_UNIT,
        .atten    = IRSENSOR_ADC_ATTEN,
        .bitwidth = IRSENSOR_ADC_BITWIDTH,
    };

    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle) == ESP_OK)
    {
        s_cali_enabled = true;
    }
    else
    {
        ESP_LOGW(TAG, "curve fitting calibration unavailable, voltage read disabled");
        s_cali_enabled = false;
    }
#endif

    ESP_LOGI(TAG, "IR sensor ADC initialized, GPIO%d, CH%d, 12 dB attenuation",
             (int)IRSENSOR_ADC_GPIO_PIN, (int)IRSENSOR_ADC_CHANNEL);

    return ESP_OK;
}

esp_err_t IRSensor_Device_Read(uint16_t *value)
{
    return IRSensor_Device_ReadRaw(value);
}

esp_err_t IRSensor_Device_ReadVoltage(uint16_t *mv)
{
    esp_err_t ret;
    uint16_t raw = 0;
    int voltage = 0;

    if (mv == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_cali_enabled)
    {
        return ESP_ERR_NOT_SUPPORTED;
    }

    ret = IRSensor_Device_ReadRaw(&raw);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = adc_cali_raw_to_voltage(s_cali_handle, raw, &voltage);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "raw to voltage failed: %s", esp_err_to_name(ret));
        return ret;
    }

    *mv = (uint16_t)voltage;

    return ESP_OK;
}
