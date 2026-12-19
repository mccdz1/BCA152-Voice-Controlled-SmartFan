idf_component_register(
    SRCS "main.c" "cloud.c" "shadow.c"
    INCLUDE_DIRS "." "../include"
    PRIV_REQUIRES esp_driver_gpio esp_timer esp_event esp_netif esp_wifi
                  espressif__mqtt espressif__cjson freertos log mbedtls nvs_flash
)
if(FAN_ENABLE_AWS)
    set(cert_dir "${CMAKE_CURRENT_LIST_DIR}/../certs")
    if(NOT EXISTS "${cert_dir}/client.crt" OR NOT EXISTS "${cert_dir}/client.key"
       OR NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/../include/settings.local.h")
        message(FATAL_ERROR "Missing private files. See aws/README.md, or build lab3_s3 for buttons only.")
    endif()
    target_add_binary_data(${COMPONENT_LIB} "${cert_dir}/client.crt" TEXT)
    target_add_binary_data(${COMPONENT_LIB} "${cert_dir}/client.key" TEXT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE FAN_DEVICE_CERT=1)
endif()
