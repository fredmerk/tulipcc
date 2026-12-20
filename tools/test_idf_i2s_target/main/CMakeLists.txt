idf_component_register(SRCS "test_i2s_faults.c"
    PRIV_REQUIRES esp_driver_i2s esp_driver_gpio esp_pm esp_mm)
target_include_directories(${COMPONENT_LIB} PRIVATE "${IDF_I2S_OVERRIDE}")
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=heap_caps_calloc" "-Wl,--wrap=esp_pm_lock_create")
