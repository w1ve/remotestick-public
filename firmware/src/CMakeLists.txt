file(GLOB APP_SRCS *.c *.cpp)
idf_component_register(
  SRCS ${APP_SRCS}
  INCLUDE_DIRS "."
  REQUIRES driver esp_lcd esp_wifi esp_event esp_netif nvs_flash esp_timer
           esp_adc esp_driver_usb_serial_jtag mbedtls mumble micro-opus json
           esp_websocket_client esp_http_server fatfs sdmmc
)
