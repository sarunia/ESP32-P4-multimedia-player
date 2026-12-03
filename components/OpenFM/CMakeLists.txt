file(GLOB SRCS "OpenFmEngine.cpp" "OpenFM.cpp" "*.cpp")
idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "."
    REQUIRES brookesia_core board driver esp_audio_codec esp_http_client json mbedtls
    WHOLE_ARCHIVE
)
