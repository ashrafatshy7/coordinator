idf_component_register(SRCS "wifi-chip.c"
                            "uart_comm.c"
                            "wifi_setup.c"
                            "device_manager.c"
                            "web_server.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_http_server esp_wifi driver freertos nvs_flash json)
