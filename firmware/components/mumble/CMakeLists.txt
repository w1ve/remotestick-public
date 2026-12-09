idf_component_register(
  SRCS
    "mumble_audio.cpp"
    "mumble_client.cpp"
    "mumble_diag.cpp"
    "mumble_gcm.cpp"
    "mumble_messages.cpp"
    "mumble_ocb2.cpp"
    "mumble_protocol.cpp"
    "mumble_socket.cpp"
    "mumble_udp.cpp"
    "mumble_varint.cpp"
    "mumble_voice.cpp"
  INCLUDE_DIRS "." "shim"
  REQUIRES mbedtls esp-tls lwip esp_netif esp_timer esp_wifi micro-opus
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE USE_ESP_IDF)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-unused-variable -Wno-unused-function)
