idf_component_register(SRCS "main.cpp"
    REQUIRES pixels_firmware_contract pixels_command_executor pixels_runtime_control
             esp_pixels_fx esp_pixels_composer cjson freertos
    EMBED_TXTFILES
        "../fixtures/set-runtime-command.synthetic.json"
        "../fixtures/patch-valid.synthetic.json"
        "../fixtures/patch-refusals.synthetic.json")
