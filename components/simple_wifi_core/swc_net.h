/*
 * swc_net.h
 *
 *  Created on: 06.11.2026
 *      Author: andreas
 */

#ifndef SIMPLE_WIFI_CORE_SWC_NET_H_
#define SIMPLE_WIFI_CORE_SWC_NET_H_

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "freertos/event_groups.h"
#include "esp_mac.h"
#include "esp_bit_defs.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_net_stack.h"
#include "esp_netif.h"
#include "esp_netif_ip_addr.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "esp_app_desc.h"
#include "nvs_flash.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#if IP_NAPT
#include "lwip/lwip_napt.h"
#endif
#include "lwip/err.h"
#include "lwip/sys.h"
#include "cJSON.h"
#include "protocol_utils.h"


#ifndef NVL
#define NVL(a,b) ((a)?(a):(b))
#endif

//#define MAX_STA_CONN      5
//#define ESP_AP_WIFI_CHANNEL 11

#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA_PSK

#define LEN_HOSTNAME 64

// don't change, see wifi_config_t
#define LEN_WIFI_SSID 32
#define LEN_WIFI_PASSWORD 64

#define WPA2_MINIMUM_PASSWORD_LENGTH 8

#define LEN_SWC_URL 64
#define LEN_SWC_JSON_ROOT 64

#define HTTP_URL_SWC_ROOT "/"

// supplemented with json_root
#define HTTP_URL_WIFI_MANAGER_AP     "ap.json" // json data with a list of accesspoints
#define HTTP_URL_WIFI_MANAGER_STATUS "status.json" // json data without list of accesspoints
#define HTTP_URL_WIFI_MANAGER_STORE  "store.html" // store WIFI data


#define SWC_STORAGE_NAME_SPACE   "SimpleWifiCore"
#define SWC_STORAGE_NAME_CFG_AP  "CFG-AP"
#define SWC_STORAGE_NAME_CFG_STA "CFG-STA"
#define SWC_STORAGE_NAME_CFG_SYS "CFG-SYS"


#define DEFAULT_AP_IP						"10.10.10.1"
#define DEFAULT_AP_GATEWAY					DEFAULT_AP_IP
#define DEFAULT_AP_NETMASK					"255.255.255.0"
#define DEFAULT_AP_MAX_CONNECTIONS		 	5
#define DEFAULT_AP_BEACON_INTERVAL 			100
#define DEFAULT_AP_CHANNEL 					7
#define DEFAULT_AP_SSID                     "donkey"
#define DEFAULT_AP_PASSWORD                 "donkeypw"
#define DEFAULT_AP_BANDWIDTH                WIFI_BW20

#define DEFAULT_STA_MAX_CONNECT_RETRIES     10 // max number of connect attempts
#define DEFAULT_STA_MAX_FAILURE_RETRY_CNT   3  // max failures per connect attempt

#define DEFAULT_HOSTNAME                    DEFAULT_AP_SSID
#define DEFAULT_SWC_URL                     HTTP_URL_SWC_ROOT"swc.html"
#define DEFAULT_JSON_ROOT                   HTTP_URL_SWC_ROOT"swc_"

// DHCP server option
#define DHCPS_OFFER_DNS             0x02

#define TIMER4TASKTIMER_TICK_TIME 1000 // 1 sec
#define QUEUE_TIMEOUT_MILLIES 500 // 500 ms
#define EVTGRPWAIT_TIMEOUT_MILLIES 500 // 500 ms
#define SEM_TAKE_WAIT_MILLIES 500

#define DEFAULT_SCAN_LIST_SIZE 20

#define DEFAULT_QUEUE_SIZE 5

//#define LOCK_WIFI_EXTENDED

bool x_lock_wifi_connection_data(int delayMillies);

#ifdef LOCK_WIFI_EXTENDED
#define lock_wifi_connection_data(a) ({ \
    bool __ret = false; \
	if (x_lock_wifi_connection_data(a) == pdTRUE) { \
		ESP_LOGI(TAG,"%s/%d: xSemaphore Take succeeded", __func__, __LINE__); \
		__ret = true; \
	} else { \
		ESP_LOGE(TAG,"%s/%d: xSemaphore Take failed", __func__, __LINE__); \
		__ret=false; \
	} \
    __ret; \
})
#else
#define lock_wifi_connection_data(a) x_lock_wifi_connection_data(a)
#endif

void x_unlock_wifi_connection_data();
#ifdef LOCK_WIFI_EXTENDED

#define unlock_wifi_connection_data() ({ \
		x_unlock_wifi_connection_data(); \
		ESP_LOGI(TAG,"%s/%d: xSemaphore Give succeeded", __func__, __LINE__); \
})
#else
#define unlock_wifi_connection_data() x_unlock_wifi_connection_data()
#endif


#define MAX_TASK_EXEC_USECS 60000000 // maximum task execution time (1 min)

typedef enum {
	APEVT_NONE,
	APEVT_STA_STARTED,        // STA started, Init->STA, STA->APSTA, APSTA->STA
	APEVT_STA_STOPPED,        // STA stopped, (AP)STA->AP
	APEVT_STA_CONNECTED,      // Connected to the remote AP
	APEVT_STA_DISCONNECTED,   // Connection to remote AP failed (wrong password, wrong ssid ...)

	APEVT_AP_STARTED,         // local AP started
	APEVT_AP_STOPPED,         // local AP stopped
	APEVT_AP_CONNECTED,       // new client connected to the local AP
	APEVT_AP_DISCONNECTED,    // client has disconnected from te local AP

	APEVT_SCAN_DONE,          // WIFI scan done
	APEVT_SCAN_FAILED,        // WIFI scan failed

	APEVT_TASKTIMER_TICK,     // Task timer tick

	// external events
	APEVT_CMD_RECONFIGURE,    // reconfigure connection with new SSID/Password
	APEVT_CMD_SCAN_START,     // scan start triggered, disable reconnect
	APEVT_CMD_AP_STOP,        // stop AP Mode
} swc_event_t;


typedef enum {
	s_wifi_init, // AP: Configured and starting, STA: check for configuration

	// STA: (client for an access point)
	// interface status
	s_wifi_sta_not_configured, // not configured, (no SSID configured, AP can be used only)
	s_wifi_sta_starting, // Interface is starting
	s_wifi_sta_started, // Interface is started, try to get a connection
	s_wifi_sta_stopping, // Interface is stopping
	s_wifi_sta_stopped, // Interface is stopped

	// connect status
	s_wifi_sta_connected, // Interface has got an IP address
	s_wifi_sta_disconnected, // Interface has lost the connection or connect failed

	// AP: (accesspoint itself)
	s_wifi_ap_starting, // starting
	s_wifi_ap_started, // started
	s_wifi_ap_stopping, // should be stopped
	s_wifi_ap_stopped, // stopped

	// WIF Scan
	s_wifi_scan_idle, // scan not started
	s_wifi_scan_is_running, // scan is started

	s_wifi_error,
} swc_wifi_status_t;

typedef struct{
	int code;
	union {
		void *ptr;
		int ival;
	} param;
} swc_queue_message_t;


typedef enum {
	wmt_start_ap   , // activate AP mode
	wmt_stop_ap    , // deactivate AP mode
	wmt_connect    , // connect to an accesspoint
	wmt_disconnect , // disconnect from an accesspoint (new credentials or no longer configured)
	wmt_wifi_scan  , // start wifi scan
	wmt_max        , // for array size
	wmt_none       , // no task
} swc_task_idx_t;

typedef enum {
	swcts_idle, // can be triggered
	swcts_triggered, // is triggered, wait for start condition
	swcts_started, // has start condition, is started
	swcts_waitfor_rearm, // task is finished, wait for rearm cycle

} swc_task_status_t;

typedef struct {
	// cycle will be decremented by a timer clock
	// 0 - start it, >0 - wait for start
	int cycle;

	bool is_triggered;
	swc_task_status_t status;

	union {
		void *ptr;
		int ival;
	} content;
} swc_task_data_t;

typedef struct swc_config_ap {
	// SoftAP
	char ap_ssid[LEN_WIFI_SSID];
	char ap_password[LEN_WIFI_PASSWORD];
	uint8_t ap_channel;
	uint8_t ap_ssid_hidden;
	wifi_bandwidth_t ap_bandwidth;
	uint16_t max_connection;
} swc_config_ap_t;

typedef struct swc_config_sta {
	// STA
	char sta_ssid[MAX_SSID_LEN+1];
	char sta_password[MAX_PASSPHRASE_LEN+1];
	bool sta_has_static_ip;
	esp_netif_ip_info_t sta_static_ip_config;
	uint16_t max_connect_retries;
	uint16_t max_failure_retry_cnt;
} swc_config_sta_t;

typedef struct swc_config_sys {
	// system and web interface
	char hostname[LEN_HOSTNAME];
	char url[LEN_SWC_URL];
	char jsonroot[LEN_SWC_JSON_ROOT];
} swc_config_sys_t;

typedef struct wifi_connection_data {
	// config data
	swc_config_ap_t cfg_ap;
	swc_config_sta_t cfg_sta;
	swc_config_sys_t cfg_sys;

	// working data
	int sta_disconnect_reason;
	char response_msg[64]; // for web interface

	// interface config
	// SoftAP
	wifi_config_t wifi_ap_config;
	esp_netif_t *esp_netif_ap;
	int ap_connection_count;
	swc_wifi_status_t ap_if_status;

	// STA
	wifi_config_t wifi_sta_config;
	esp_netif_t *esp_netif_sta;
	swc_wifi_status_t sta_if_status;
	swc_wifi_status_t sta_connect_status;
	esp_netif_ip_info_t sta_ip_info;
	int retry_num; // connect retries

	// WiFi scan
	int scan_number; // number of detected networks if wifi scan is done

	// Tasks
	swc_task_data_t tasks[wmt_max];
	swc_task_idx_t active_task;

} swc_connection_data_t;


char* wifi_mode2text(wifi_mode_t mode);
char* wifi_status2text(swc_wifi_status_t sts);
char* auth_mode2text(int authmode);

esp_err_t init_simple_wifi_core();

void get_wifi_connection_data(swc_connection_data_t *data);
cJSON* swc_get_ap_list_json();

bool swc_get_handler(httpd_req_t *req);

esp_err_t swc_erase_config();


#endif /* SIMPLE_WIFI_CORE_SWC_NET_H_ */
