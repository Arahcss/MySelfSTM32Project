set(src_dirs
    WIFI_Device
)

set(include_dirs
    WIFI_Device
)

set(requires
    esp_wifi
    nvs_flash
    esp_netif
    esp_event
)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})
component_compile_options(-ffast-math -O3 -Wno-error=format=-Wno-format)