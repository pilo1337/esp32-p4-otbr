if(IDF_TARGET STREQUAL "linux")
    # Host tests cover the pure sources.
    idf_component_register(SRCS "rtttl.c" "sound_request.c" "aweight.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES espressif__cjson)
    return()
endif()

# The speaker exists on the ESP32-P4-NANO only (ES8311 + NS4150B); other boards compile the stubs of sound.c. The
# requirements stay unconditional: IDF expands them in a pass that does not see OTBR_BOARD_ID.
if("${OTBR_BOARD_ID}" STREQUAL "ESP32-P4-NANO")
    set(_sound_es8311 1)
else()
    set(_sound_es8311 0)
endif()

idf_component_register(SRCS "rtttl.c" "sound_request.c" "aweight.c" "sound.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES espressif__cjson espressif__esp_codec_dev esp_driver_gpio esp_driver_i2c esp_driver_i2s freertos log)
target_compile_definitions(${COMPONENT_LIB} PRIVATE "OTBR_SOUND_ES8311=${_sound_es8311}")
