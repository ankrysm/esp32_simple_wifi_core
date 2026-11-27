idf_component_register(SRCS 
	#ap_net.c 
	ap_main.c
	#ap_http.c
	#ap_wifi_list.c
 REQUIRES esp_wifi nvs_flash esp_http_server esp_timer cjson protocol_utils simple_wifi_core  console
 EMBED_FILES index.html favicon.ico
 INCLUDE_DIRS ".")
