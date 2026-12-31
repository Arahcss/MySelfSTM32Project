set(src_dirs
    LED_Device
    Key_Device
    RGB_Device
    WIFI_AP_Device
)

set(include_dirs
    LED_Device
    Key_Device
    RGB_Device
    WIFI_AP_Device
)

set(requires
    driver
    led_strip
    esp_wifi
    esp_netif
    esp_event
    nvs_flash
)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})
component_compile_options(-ffast-math -O3 -Wno-error=format=-Wno-format)