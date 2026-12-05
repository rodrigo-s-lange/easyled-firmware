idf_component_register(SRCS "pixels_runtime_control.cpp"
    INCLUDE_DIRS "include"
    REQUIRES cjson pixels_firmware_contract pixels_command_executor esp_pixels_fx esp_pixels_composer)
