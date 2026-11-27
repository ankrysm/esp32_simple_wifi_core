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

#define MAX_WIFI_CONNECT_RETRY 10
#define MAX_STA_CONN      5
#define ESP_AP_WIFI_CHANNEL 11

#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA_PSK

#define LEN_STA_HOSTNAME 64
#define WPA2_MINIMUM_PASSWORD_LENGTH 8

#define LEN_WIFI_MANAGER_URL 64
#define LEN_WIFI_MANAGER_JSON_ROOT 64


#define HTTP_URL_WIFI_MANAGER_ROOT "/"
#define HTTP_URL_WIFI_MANAGER_MAIN   "wifi.html" // main page

// supplemented with json_root
#define HTTP_URL_WIFI_MANAGER_AP     "ap.json" // json data with a list of accesspoints
#define HTTP_URL_WIFI_MANAGER_STATUS "status.json" // json data without list of accesspoints
#define HTTP_URL_WIFI_MANAGER_STORE  "store.html" // store WIFI data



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


#define DEFAULT_AP_IP						"10.10.10.1"
#define DEFAULT_AP_GATEWAY					DEFAULT_AP_IP
#define DEFAULT_AP_NETMASK					"255.255.255.0"
#define DEFAULT_AP_MAX_CONNECTIONS		 	4
#define DEFAULT_AP_BEACON_INTERVAL 			100
#define DEFAULT_AP_CHANNEL 					7

/*DHCP server option*/
#define DHCPS_OFFER_DNS             0x02

#define TIMER4TASKTIMER_TICK_TIME 1000 // 1 sec
#define QUEUE_TIMEOUT_MILLIES 500 // 500 ms
#define QUEUE_SEND_TIMEOUT_MILLIES 500 // 500 ms
#define EVTGRPWAIT_TIMEOUT_MILLIES 500 // 500 ms
#define STOP_SCAN_TIME        20000000 // AP lifetime until stop scan in usec (20 sec)

#define DEFAULT_SCAN_LIST_SIZE 20

#define DEFAULT_QUEUE_SIZE 5
#define DEFAULT_QUEUE_CAP  (DEFAULT_QUEUE_SIZE-1)

#define MAX_TASK_EXEC_USECS 10000000 // maximum task execution time
/*
#define APEVT_STA_STARTED      0x0001 // (0) STA started, Init->STA, STA->APSTA, APSTA->STA
#define APEVT_STA_STOPPED      0x0002 // (1) STA stopped, (AP)STA->AP
#define APEVT_STA_CONNECTED    0x0004 // (2) Connected to the remote AP
#define APEVT_STA_DISCONNECTED 0x0008 // (3) Connection to remote AP failed (wrong password, wrong ssid ...)

#define APEVT_AP_STARTED       0x0010 // (4) local AP started
#define APEVT_AP_STOPPED       0x0020 // (5) local AP stopped
#define APEVT_AP_CONNECTED     0x0040 // (6) new client connected to the local AP
#define APEVT_AP_DISCONNECTED  0x0080 // (7) client has disconnected from te local AP

#define APEVT_SCAN_START       0x0100 // (8) WIFI scan start
#define APEVT_SCAN_DONE        0x0200 // (9) WIFI scan done
#define APEVT_SCAN_FAILED      0x0400 // (10) WIFI scan failed

#define APEVT_TASKTIMER_TICK   0x0800 // (11) Task timer tick

// external events
#define APEVT_CMD_RECONFIGURE  0x1000 // (12) reconfigure connection with new SSID/Password
#define APEVT_CMD_SCAN_START   0x2000 // (13) scan start triggered, disable reconnect
#define APEVT_CMD_AP_STOP      0x4000 // (14) stop AP Mode
*/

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

	APEVT_SCAN_START,         // WIFI scan start
	APEVT_SCAN_DONE,          // WIFI scan done
	APEVT_SCAN_FAILED,        // WIFI scan failed

	APEVT_TASKTIMER_TICK,     // Task timer tick

	// external events
	APEVT_CMD_RECONFIGURE,    // reconfigure connection with new SSID/Password
	APEVT_CMD_SCAN_START,     // scan start triggered, disable reconnect
	APEVT_CMD_AP_STOP,        // stop AP Mode
} wm_event_t;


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
	s_wifi_sta_disconnected, // Interface has lost  the connection or connect failed

	// AP: (accesspoint itself)
	s_wifi_ap_starting, // starting
	s_wifi_ap_started, // started
	s_wifi_ap_stopping, // should be stopped
	s_wifi_ap_stopped, // stopped

	// WIF Scan
	s_wifi_scan_idle, // scan not started
	//s_wifi_scan_starting, // scan is starting
	s_wifi_scan_is_running, // scan is started
	//s_wifi_scan_disabled, // too much scans
	//s_wifi_scan_failed, // could not be started or error while scanning

	s_wifi_error,
} t_wifi_status;

/////////////////////////////////////////////////////////////////////////////

typedef enum {
	wmm_init,
	wmm_sta, // STA only
	wmm_apsta, // AP+STA
	wmm_ap, // AP only
} wm_mode_t;

typedef enum {
	wmt_none        = 0x0000, // no task
	wmt_start_sta   = 0x0001, // activate STA mode
	wmt_stop_sta    = 0x0002, // deactivate STA mode
	wmt_start_ap    = 0x0004, // activate AP mode
	wmt_stop_ap     = 0x0008, // deactivate AP mode
	wmt_connect     = 0x0010, // connect to an accesspoint
	wmt_disconnect  = 0x0020, // disconnect from an accesspoint (no longer configured)
	wmt_reconfigure = 0x0040, // disconnect - set new SSID/PW - connect
	wmt_wifi_scan   = 0x0080, // start wifi scan
} wm_task_t;



typedef struct{
	int code;
	void *param;
} wm_queue_message_t;



/////////////////////////////////////////////////////////////////////////////
typedef struct wm_config {
	char *hostname;
	char *ap_ssid;
	char *ap_password;
	int ap_channel;
	char *url;
	char *jsonroot;

} wm_config_t;


typedef struct wifi_connection_data {
	// config data
	char ap_ssid[MAX_SSID_LEN+1];
	char ap_passwd[MAX_PASSPHRASE_LEN+1];
	int ap_channel;

	char url[LEN_WIFI_MANAGER_URL];
	char jsonroot[LEN_WIFI_MANAGER_JSON_ROOT];

	char sta_ssid[MAX_SSID_LEN+1];
	char sta_passwd[MAX_PASSPHRASE_LEN+1];

	char hostname[LEN_STA_HOSTNAME];

	// working data
	// interface config
	wifi_config_t wifi_ap_config;
	esp_netif_t *esp_netif_ap;
	wifi_config_t wifi_sta_config;
	esp_netif_t *esp_netif_sta;

	int ap_connection_count;
	t_wifi_status ap_if_status;

	t_wifi_status sta_if_status;
	t_wifi_status sta_connect_status;
	esp_netif_ip_info_t sta_ip_info;

	int scan_number; // number of detected networks if wifi scan is done
	int scan_repeats;

	//t_wifi_manager_phase wm_phase;
	wm_mode_t wm_mode; // processing mode
	wifi_mode_t wifi_mode; // for check for change, STA or AP or APSTA
	int retry_num; // connect retries

	// tasks
	wm_task_t active_tasks;
	wm_task_t last_task; // last queued task
	int64_t task_creation_usecs;
} t_wifi_connection_data;




char* wifi_mode2text(wifi_mode_t mode);
char* wifi_status2text(t_wifi_status sts);
char* auth_mode2text(int authmode);
char *swc_mode2text(wm_mode_t mode);

esp_err_t init_simple_wifi_core(wm_config_t *config);

void get_wifi_connection_data(t_wifi_connection_data *data);
//esp_err_t reconfigure_wifi_sta(char *ssid, char *password);
//t_wifi_status wait_for_connect(int waitmillies);
cJSON* swc_get_ap_list_json();
//void trigger_start_wifi_scan();
//void trigger_stop_wifi_scan();
//void trigger_new_mode(char *mode);

bool swc_get_handler(httpd_req_t *req);


#endif /* SIMPLE_WIFI_CORE_SWC_NET_H_ */
