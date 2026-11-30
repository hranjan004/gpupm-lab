idf_component_register(SRCS "app.c" "sensor.c" "update.c" "network.c" "../../core/recovery.c"
 INCLUDE_DIRS "." "../../core"
 REQUIRES app_update nvs_flash esp_timer esp_wifi esp_event esp_netif esp_http_client mbedtls esp_driver_i2c esp_driver_uart esp_driver_usb_serial_jtag)
