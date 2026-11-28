/*
 * ap_main.c
 *
 *  Created on: 06.11.2026
 *      Author: andreas
 *
 *  This is an example for using the simple wifi core
 */


#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_net_stack.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#if IP_NAPT
#include "lwip/lwip_napt.h"
#endif
#include "lwip/err.h"
#include "lwip/sys.h"

#include "esp_mac.h"
#include "esp_http_server.h"
#include "protocol_utils.h"

//#include "ap_http.h"
#include "swc_net.h"
#include "mdns.h"


static const char *TAG = "MAIN";

#define HTTP_URL_ROOT "/"
#define HTTP_URL_FAVICON   HTTP_URL_ROOT"favicon.ico"
#define HTTP_URL_MAIN      HTTP_URL_ROOT"index.html"

extern const uint8_t favicon_ico_start[] asm("_binary_favicon_ico_start");
extern const uint8_t favicon_ico_end[]   asm("_binary_favicon_ico_end");

extern const uint8_t index_html_start[] asm("_binary_index_html_start");
extern const uint8_t index_html_end[]   asm("_binary_index_html_end");

static int count =0;

// Handler für GET-Anfragen auf die Hauptseite ( root / )
static esp_err_t root_get_handler(httpd_req_t *req) {
	count++;
	ESP_LOGI(TAG, "%s: uri '%s' called, count=%d", __func__, req->uri, count);


	if(strcmp(req->uri, HTTP_URL_FAVICON) == 0){
		const size_t favicon_size = favicon_ico_end - favicon_ico_start;

		// Set content type for ICO files
		httpd_resp_set_type(req, "image/x-icon");

		// Send the binary data
		httpd_resp_send(req, (const char *)favicon_ico_start, favicon_size);

	} else if ( swc_get_handler(req)) {
		// wifi manager url processes
		ESP_LOGI(TAG,"%s: was for wifi manager", __func__);

	} else if( strcmp(req->uri, HTTP_URL_ROOT) == 0 || strcmp(req->uri, HTTP_URL_MAIN) == 0){

		// main page
		// httpd_resp_set_hdr(req, HTTP_CACHE_CONTROL_HEADER, HTTP_CACHE_CONTROL_DATA);
		httpd_resp_set_type(req, "text/html");
		httpd_resp_send(req, (char*)index_html_start, index_html_end - index_html_start);

	} else {
		httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "nothing found here\n");

	}

    return ESP_OK;
}


// URI-Struktur für die Zuordnung des Handlers
static const httpd_uri_t root_uri_get = {
    .uri       = "*",
    .method    = HTTP_GET,
    .handler   = root_get_handler,
    .user_ctx  = NULL
};


// Startet den HTTP-Server
httpd_handle_t start_webserver(void) {
    httpd_handle_t server = NULL;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
	config.uri_match_fn = httpd_uri_match_wildcard;


    ESP_LOGI(TAG, "Starte HTTP-Server auf Port: '%d'", config.server_port);
    if (httpd_start(&server, &config) == ESP_OK) {
        // Registrierung der URI-Handler
        httpd_register_uri_handler(server, &root_uri_get);
        return server;
    }

    ESP_LOGI(TAG, "Fehler beim Starten des Servers!");
    return NULL;
}

/**
 * starts the mdns service with a host name from config or a generic host name from the MAC address
 */
esp_err_t mdns_start_service(const char *hostname) {
    //initialize mDNS service

    ESP_LOGI(TAG, "%s: initialise mDNS", __func__);
    esp_err_t err = mdns_init();
    if (err) {
        ESP_LOGE(TAG, "%s: MDNS Init failed: %d", __func__, err);
        return ESP_FAIL;
    }

    mdns_hostname_set(hostname);
    mdns_instance_name_set(hostname);

    ESP_LOGI(TAG, "%s: mDNS for '%s' started", __func__, hostname);

    return ESP_OK;
}


void app_main(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    //Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // xxxxx();
    // *
    // Initialize networking
    ESP_LOGI("main", "%s: INIT NETWORK **********************", __func__);

    wm_config_t wm_config ={
    	.hostname = "monkey",
		.ap_ssid = "donkey",
		.ap_password = "donkeypw",
		.ap_channel = 4,
		.url = "swc.html",
		.jsonroot = "swc_"
    };

    ESP_ERROR_CHECK(init_simple_wifi_core(&wm_config));

    start_webserver();

    mdns_start_service(wm_config.hostname);

    ESP_LOGI("main", "%s: MAIN LOOP **********************", __func__);

    int delay = 10000; // 10 sec
    while(1) {
    	vTaskDelay( pdMS_TO_TICKS(delay) );

    	t_wifi_connection_data wm_data;
    	get_wifi_connection_data(&wm_data);

    	wifi_mode_t wifi_mode=WIFI_MODE_NULL;
    	esp_wifi_get_mode(&wifi_mode);


    	ESP_LOGI(TAG, "%s: status AP:'%s'/%s, STA:'%s'/%s/%s, MODE:%s, free_heap_size=%u, minimum_free_heap_size=%u"
    			, __func__
				, wm_data.ap_ssid
				, wifi_status2text(wm_data.ap_if_status)
				, wm_data.sta_ssid
				, wifi_status2text(wm_data.sta_if_status)
				, wifi_status2text(wm_data.sta_connect_status)
//				, swc_mode2text(wm_data.wm_mode)
//				, wifi_mode2text(wm_data.wifi_mode)
				, wifi_mode2text(wifi_mode)
				, esp_get_free_heap_size()
				, esp_get_minimum_free_heap_size()
    	);

    }
	// */
}

