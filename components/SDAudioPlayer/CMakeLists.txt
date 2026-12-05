idf_component_register(SRCS "SDAudioPlayer.cpp" "SDAudioEngine.cpp" "SDFileCatalog.cpp" "SDMetadata.cpp"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core board driver esp_audio_codec esp_driver_gpio esp_timer OpenFM
    WHOLE_ARCHIVE)
