file(GLOB SRCS "OpenFmCatalog.cpp" "OpenFmMetadata.cpp" "OpenFM.cpp" "OpenFmEngine.cpp" "*.cpp")
idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "."
    REQUIRES brookesia_core board driver esp_audio_codec esp_http_client json mbedtls esp_driver_pcnt esp_timer esp_driver_gpio
    WHOLE_ARCHIVE
)
