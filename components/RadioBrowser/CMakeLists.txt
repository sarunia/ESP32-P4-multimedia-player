idf_component_register(SRCS "RadioBrowser.cpp" "BrowserApi.cpp" "BrowserPcmTap.cpp" "BrowserArtwork.cpp"
    INCLUDE_DIRS "."
    REQUIRES InternetRadio OpenFM SDAudioPlayer brookesia_core board esp_timer esp_http_client mbedtls json nvs_flash
    WHOLE_ARCHIVE)

# Passive PCM tap; inactive unless RadioBrowser owns playback.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=xStreamBufferReceive")
