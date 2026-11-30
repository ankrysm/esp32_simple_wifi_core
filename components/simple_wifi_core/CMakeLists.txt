idf_component_register(
	SRCS swc_net.c
    INCLUDE_DIRS "."
    REQUIRES esp_app_format esp_wifi nvs_flash esp_http_server esp_timer cjson protocol_utils
    EMBED_FILES wifi.html
)
                    
component_compile_options(-Wno-error=format= -Wno-format)