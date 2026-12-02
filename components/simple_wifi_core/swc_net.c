/*
 *
 * Simple WiFi Core
 *
 * swc_net.c
 *
 *  Created on: 06.11.2026
 *      Author: andreas
 *
 */

#include "swc_net.h"

static const char *TAG = "SWC";

static char HTTP_CACHE_CONTROL_HEADER[]="Cache-Control";
static char HTTP_CACHE_CONTROL_DATA[]= "no-store, no-cache, must-revalidate, max-age=0";
static char HTTP_PRAGME_HEADER[]= "Pragma";
static char HTTP_PRAGME_DATA[]= "no-cache";

extern const uint8_t wifi_html_start[] asm("_binary_wifi_html_start");
extern const uint8_t wifi_html_end[] asm("_binary_wifi_html_end");

static swc_connection_data_t swc_data;

static TimerHandle_t timer4tasktimer_tick = NULL;

static EventGroupHandle_t s_wifi_event_group;

//static QueueHandle_t wm_task_queue;
static QueueHandle_t wm_event_queue;

static SemaphoreHandle_t wifi_connection_data_mutex = NULL;

static cJSON *ap_array = NULL;

static esp_err_t swc_read_config();
static esp_err_t swc_store_config();


bool x_lock_wifi_connection_data(int delayMillies) {

	if (xSemaphoreTake(wifi_connection_data_mutex, pdMS_TO_TICKS(delayMillies)) == pdTRUE) {
		//ESP_LOGI(TAG,"%s: xSemaphoreTake succeeded", __func__);
		return true;
	} else {
		//ESP_LOGE(TAG,"%s: xSemaphoreTake failed", __func__);
		return false;
	}
}


void x_unlock_wifi_connection_data() {
	xSemaphoreGive(wifi_connection_data_mutex);
}

void get_wifi_connection_data(swc_connection_data_t *data) {
	memset(data, 0, sizeof(swc_connection_data_t));

	if ( lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {
		memcpy(data, &swc_data, sizeof(swc_connection_data_t));
		unlock_wifi_connection_data();
	} else {
		ESP_LOGE(TAG, "%s: lock_wifi_connection_data failed", __func__);
	}
}

char* wifi_mode2text(wifi_mode_t mode) {
	switch(mode) {
	case WIFI_MODE_NULL:  return "NULL";
	case WIFI_MODE_STA:   return "STA";
	case WIFI_MODE_AP:    return "AP";
	case WIFI_MODE_APSTA: return "APSTA";
	case WIFI_MODE_NAN:   return "NAN";
	case WIFI_MODE_MAX:   return "MAX";
	default:              return "???";
	}
}
char* wifi_status2text(swc_wifi_status_t sts) {
	switch(sts) {
	case s_wifi_init: return "INIT";

	case s_wifi_sta_not_configured: return "NOT_CONFIGURED";
	case s_wifi_sta_starting: return "STARTING";
	case s_wifi_sta_started: return "STARTED";
	case s_wifi_sta_stopping: return "STOPPING";
	case s_wifi_sta_stopped: return "STOPPED";

	case s_wifi_sta_connected: return "CONNECTED";
	case s_wifi_sta_disconnected: return "DISCONNECTED";

	case s_wifi_ap_starting: return "AP_STARTING";
	case s_wifi_ap_started: return "AP_STARTED";
	case s_wifi_ap_stopping: return "AP_STOPPING";
	case s_wifi_ap_stopped: return "AP_STOPPED";

	case s_wifi_scan_idle: return "SCAN IDLE";
	case s_wifi_scan_is_running: return "SCAN IS RUNNING";

	case s_wifi_error: return "ERROR";
	default: return "???";
	}
}

char* auth_mode2text(int authmode) {
    switch (authmode) {
    case WIFI_AUTH_OPEN:                 return "OPEN";
    case WIFI_AUTH_OWE:                  return "OWE";
    case WIFI_AUTH_WEP:                  return "WEP";
    case WIFI_AUTH_WPA_PSK:              return "WPA_PSK";
    case WIFI_AUTH_WPA2_PSK:             return "WPA2_PSK";
    case WIFI_AUTH_WPA_WPA2_PSK:         return "WPA_WPA2_PSK";
    case WIFI_AUTH_ENTERPRISE:           return "ENTERPRISE";
    case WIFI_AUTH_WPA3_PSK:             return "WPA3_PSK";
    case WIFI_AUTH_WPA2_WPA3_PSK:        return "WPA2_WPA3_PSK";
    case WIFI_AUTH_WPA3_ENTERPRISE:      return "WPA3_ENTERPRISE";
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE: return "WPA2_WPA3_ENTERPRISE";
    case WIFI_AUTH_WPA3_ENT_192:         return "WPA3_ENT_192";
    case WIFI_AUTH_DPP:                  return "DPP";
    case WIFI_AUTH_UNKNOWN:              return "UNKNOWN";
    default:                             return "UNEXPECTED";
    }
}

char* swc_task2text(swc_task_idx_t task) {
	switch(task) {
	case wmt_start_ap:    return "T_START_AP";
	case wmt_stop_ap:     return "T_STOP_AP";
	case wmt_connect:     return "T_CONNECT";
	case wmt_disconnect:  return "T_DISCONNECT";
	case wmt_wifi_scan:   return "T_WIFI_SCAN";
	case wmt_max:         return "T_MAX";
	case wmt_none:        return "T_NONE";
	default:              return "T_???";
	}
}

char *swc_task_status2text(swc_task_status_t status) {
	switch(status) {
	case swcts_idle:          return "TS_IDLE";
	case swcts_triggered:     return "TS_TRIGGERED";
	case swcts_started:       return "TS_STARTED";
	case swcts_waitfor_rearm: return "TS_W4REARM";
	default:                  return "???";
	}
}

char *swc_event2text(swc_event_t event) {
	switch (event) {
	case APEVT_NONE:             return "E_NONE";
	case APEVT_STA_STARTED:      return "E_STA_STARTED";
	case APEVT_STA_STOPPED:      return "E_STA_STOPPED";
	case APEVT_STA_CONNECTED:    return "E_STA_CONNECTED";
	case APEVT_STA_DISCONNECTED: return "E_STA_DISCONNECTED";

	case APEVT_AP_STARTED:       return "E_AP_STARTED";
	case APEVT_AP_STOPPED:       return "E_AP_STOPPED";
	case APEVT_AP_CONNECTED:     return "E_AP_CONNECTED";
	case APEVT_AP_DISCONNECTED:  return "E_AP_DISCONNECTED";

	case APEVT_SCAN_DONE:        return "E_SCAN_DONE";
	case APEVT_SCAN_FAILED:      return "E_SCAN_FAILED";

	case APEVT_TASKTIMER_TICK:   return "E_TASKTIMER_TICK";

	case APEVT_CMD_RECONFIGURE:  return "E_CMD_RECONFIGURE";
	case APEVT_CMD_SCAN_START:   return "E_CMD_SCAN_START";
	case APEVT_CMD_AP_STOP:      return "E_CMD_AP_STOP";
	default:                     return "E_???";
	}
}



/**
 * set a new wifi mode
 */
static wifi_mode_t swc_set_new_wifi_mode(wifi_mode_t new_wifi_mode) {

	bool doit = true;

	wifi_mode_t old_wifi_mode=WIFI_MODE_NULL;
	wifi_mode_t ret = WIFI_MODE_NULL;

	esp_wifi_get_mode(&old_wifi_mode);

	if ( old_wifi_mode == new_wifi_mode) {
		ESP_LOGI(TAG, "%s: nothing to do, old == new %d(%s)", __func__
				, new_wifi_mode, wifi_mode2text(new_wifi_mode));
		doit = false;
	}

	if ( !doit)
		return WIFI_MODE_NULL;

	ESP_LOGI(TAG,"%s: set wifi mode from %d(%s) to %d(%s)"
			, __func__
			, old_wifi_mode, wifi_mode2text(old_wifi_mode)
			, new_wifi_mode, wifi_mode2text(new_wifi_mode)
	);

	esp_err_t rc;

	do{
		// Set new mode
		ESP_LOGI(TAG, "%s: esp_wifi_set_mode....", __func__);
		rc = esp_wifi_set_mode(new_wifi_mode);
		if ( rc != ESP_OK) {
			ESP_LOGW(TAG, "%s: esp_wifi_set_mode failed rc=%d(%s)", __func__, rc, esp_err_to_name(rc));
			break;
		}

		// Restart the Wi-Fi driver
		ESP_LOGI(TAG, "%s: esp_wifi_start....", __func__);
		rc = esp_wifi_start();
		if ( rc != ESP_OK) {
			ESP_LOGW(TAG, "%s: esp_wifi_start failed rc=%d(%s)", __func__, rc, esp_err_to_name(rc));
			break;
		}

		// Connect to the configured AP if STA mode
		if (new_wifi_mode == WIFI_MODE_STA) {
			ESP_LOGI(TAG, "%s: esp_wifi_connect....", __func__);
			rc = esp_wifi_connect();
			if ( rc != ESP_OK) {
				ESP_LOGW(TAG, "%s: esp_wifi_connect failed rc=%d(%s)", __func__, rc, esp_err_to_name(rc));
				break;
			}
		}
		ret = new_wifi_mode;
	} while(0);

	return ret;

}

/**
 * start a wifi scan
 */
static esp_err_t swc_start_wifi_scan() {
	ESP_LOGI(TAG,"%s: start wifi scan", __func__);

	wifi_scan_config_t scan_cfg = {
			.ssid = NULL,
			.bssid = NULL,
			.channel = 0,       // all channels
			.show_hidden = true,
	};
	// start with no blocking (last parameter false)
	return esp_wifi_scan_start(&scan_cfg, false);
}


static int swc_get_cycle_for_task4start(swc_task_idx_t task ){

	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return -1;
	}

	switch(task) {
	case wmt_stop_ap: return 20; // some delay
	default: return 0; // start task immediately
	}
	return -1;
}

static int swc_get_cycle_for_task4check_run(swc_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return -1;
	}
	return 60;
}

static int swc_get_cycle_for_task4rearm(swc_task_idx_t task ){

	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return -1;
	}

	switch(task) {
	case wmt_connect: return 10;
	case wmt_wifi_scan: return 10;
	default: return 0; // restart task immediately
	}
	return -1;
}

static swc_task_data_t *swc_add_task(swc_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return NULL;
	}

	swc_task_data_t *t = &swc_data.tasks[task];

	t->is_triggered = true;

	if (t->status == swcts_idle) {
		t->cycle = swc_get_cycle_for_task4start(task);
		t->status = swcts_triggered;

		ESP_LOGI(TAG, "%s: task:%s activated, status:%s, cycles:%d"
				, __func__
				, swc_task2text(task)
				, swc_task_status2text(t->status)
				, t->cycle);

	} else {
		ESP_LOGI(TAG, "%s: task:%s is already activated, status:%s, cycles:%d"
				, __func__
				, swc_task2text(task)
				, swc_task_status2text(t->status)
				, t->cycle);
	}

	if ( xTimerIsTimerActive(timer4tasktimer_tick) == pdFALSE ) {
		xTimerStart(timer4tasktimer_tick, 0);
		ESP_LOGI(TAG, "%s: task timer for ticks started", __func__);
	}


	return t;
}

static swc_task_data_t *swc_stop_task(swc_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return NULL;
	}

	swc_task_data_t *t = &swc_data.tasks[task];

	if ( t->status == swcts_idle) {
		ESP_LOGI(TAG, "%s: task:%s, status is IDLE"
				, __func__
				, swc_task2text(task)
		);
		return t;
	}
	int old_cycles = t->cycle;
	swc_task_status_t old_status = t->status;

	t->cycle = swc_get_cycle_for_task4rearm(task);
	t->status = swcts_waitfor_rearm;

	char *info="";
	if (task == swc_data.active_task) {
		swc_data.active_task = wmt_none;
		info=", was active task";
	}
	ESP_LOGI(TAG, "%s: task:%s, status:%s->%s, cycles:%d->%d%s"
			, __func__
			, swc_task2text(task)
			, swc_task_status2text(old_status), swc_task_status2text(t->status)
			, old_cycles, t->cycle
			, info
	);

	return t;
}


static esp_err_t swc_add_event(swc_queue_message_t *msg){

	ESP_LOGI(TAG, "%s: store event %d(%s)", __func__, msg->code, swc_event2text(msg->code));

	BaseType_t rc = xQueueSend( wm_event_queue, msg, pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));
	if ( rc != pdTRUE) {
		ESP_LOGW(TAG, "%s: xQueueSend event %d failed", __func__, msg->code);
	}
	return rc == pdTRUE ? ESP_OK : ESP_FAIL;
}


/**
 * task execution timer callback
 */
static void swc_cb_tasktimer_tick( TimerHandle_t xTimer ){
	ESP_LOGI(TAG, "%s: tick!", __func__);

	xEventGroupSetBits(s_wifi_event_group, APEVT_TASKTIMER_TICK);
}

/**
 * WIFI Eventhandler
 * receives WIFI or IP events and sets bits in the eventgroup
 */
static void swc_wifi_event_handler(
		void *arg,
		esp_event_base_t event_base,
		int32_t event_id,
		void *event_data)
{
	char info[64];
	swc_event_t evt;
	swc_queue_message_t msg = {.code=0, .param.ptr=NULL};

	//ESP_LOGI(TAG, "%s: base:%s, id:%d", __func__ , event_base, event_id);
	snprintf(info, sizeof(info), "%s: base:%s, id:%ld", __func__ , event_base, event_id);

	if (event_base == WIFI_EVENT) {
		switch(event_id) {

		// ************ STA ************************
		case WIFI_EVENT_STA_START: {
			// STA interface started
			evt = APEVT_STA_STARTED;
			ESP_LOGI(TAG, "%s, Station started evt:%s", info, swc_event2text(evt));
			msg.code = evt;
			swc_add_event(&msg);
		}
		break;

		case WIFI_EVENT_STA_STOP: {
			// STA interface stopped
			evt = APEVT_STA_STOPPED;
			ESP_LOGI(TAG, "%s, Station stopped, evt:%s", info, swc_event2text(evt));
			msg.code = evt;
			swc_add_event(&msg);
		}
		break;

		case WIFI_EVENT_STA_CONNECTED: {
			// status "connected" will be set on "got IP"
			wifi_event_sta_connected_t *event = (wifi_event_sta_connected_t *) event_data;
			ESP_LOGI(TAG, "%s, STA connected SSID:%s, AID=%d",
					info, event->ssid, event->aid);

		}
		break;

		case WIFI_EVENT_STA_DISCONNECTED: {
			// connection lost
			evt = APEVT_STA_DISCONNECTED;

			// possible reasons:
			// * ssid isn't available anymore (reason 3)
			// * invalid ssid (reason 201)
			// * invalid password (reason 15)
			wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *) event_data;

			ESP_LOGI(TAG, "%s, STA disconnected, SSID:%s, reason:%d, evt:%s"
					, info
					, event->ssid
					, event->reason
					, swc_event2text(evt)
			);

			msg.code = evt;
			msg.param.ival = event->reason;
			swc_add_event(&msg);
		}
		break;

		// ******** AP ******************
		case WIFI_EVENT_AP_START:
			evt = APEVT_AP_STARTED;

			ESP_LOGI(TAG, "%s, AP started, evt:%s", info,  swc_event2text(evt));

			msg.code = evt;
			swc_add_event(&msg);
			break;

		case WIFI_EVENT_AP_STOP:
			evt = APEVT_AP_STOPPED;
			ESP_LOGI(TAG, "%s, AP stopped, evt:%s", info, swc_event2text(evt));
			msg.code = evt;
			swc_add_event(&msg);
			break;

		case WIFI_EVENT_AP_STACONNECTED: {
			evt = APEVT_AP_CONNECTED;
			// client has connected to AP, (status "connected" will be set on "IP to client")
			wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *) event_data;
			ESP_LOGI(TAG, "%s, AP client "MACSTR" has joined, AID=%d, evt=%s", info, MAC2STR(event->mac), event->aid,  swc_event2text(evt));
			msg.code = evt;
			swc_add_event(&msg);
		}
		break;

		case WIFI_EVENT_AP_STADISCONNECTED: {
			evt = APEVT_AP_DISCONNECTED;
			// client has disconnected from AP
			wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *) event_data;
			ESP_LOGI(TAG, "%s, AP client "MACSTR" has left, AID=%d, reason:%d, evt:%s", info, MAC2STR(event->mac), event->aid, event->reason,  swc_event2text(evt));
			msg.code = evt;
			swc_add_event(&msg);
		}
		break;

		// ****** WIFI SCAN ************************
		case WIFI_EVENT_SCAN_DONE: {
			evt = APEVT_SCAN_DONE;
			wifi_event_sta_scan_done_t *event=(wifi_event_sta_scan_done_t*) event_data;
			ESP_LOGI(TAG, "%s, scan done, status:%d, number:%d, evt=%s"
					, info
					, event->status // 0-success, 1 failure
					, event->number // number of scan results
					, swc_event2text(evt)
			);
			// store the evt results
			swc_data.scan_number = 0;
			if ( lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {
				swc_data.scan_number = event->number;
				unlock_wifi_connection_data();
			}
			msg.code = evt;
			swc_add_event(&msg);
		}
		break;

		default:
			//ESP_LOGI(TAG, "%s, ignored", info);
			break;
		}

	} else if (event_base == IP_EVENT) {

		switch (event_id) {
		case IP_EVENT_ASSIGNED_IP_TO_CLIENT: {
			evt = APEVT_AP_CONNECTED;
			const ip_event_assigned_ip_to_client_t *e = (const ip_event_assigned_ip_to_client_t *)event_data;
			ESP_LOGI(TAG, "%s, Assigned IP to client: " IPSTR ", MAC=" MACSTR ", hostname='%s', evt:%s"
					, info
					, IP2STR(&e->ip)
					, MAC2STR(e->mac)
					, e->hostname
					, swc_event2text(evt)
			);
			msg.code = evt;
			swc_add_event(&msg);
		}
			break;

		case IP_EVENT_STA_GOT_IP: {
			evt = APEVT_STA_CONNECTED;
			ip_event_got_ip_t *event = (ip_event_got_ip_t *) event_data;
			// store some IP Info
			if ( lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {
				// store some network info ...
				memcpy(&swc_data.sta_ip_info, &event->ip_info, sizeof(swc_data.sta_ip_info));
				unlock_wifi_connection_data();
			}

			ESP_LOGI(TAG, "%s, got IP:" IPSTR" MASK:"IPSTR" GW:"IPSTR", evt:%s"
					, info
					, IP2STR(&event->ip_info.ip)
					, IP2STR(&event->ip_info.netmask)
					, IP2STR(&event->ip_info.gw)
					, swc_event2text(evt)
			);
			msg.code = evt;
			swc_add_event(&msg);
		}
			break;

		default:
			ESP_LOGI(TAG, "%s, ignored", info);
			break;
		}

	} else {
		ESP_LOGE(TAG, "%s, unexpected event base", info);
	}
}

static void swc_check_sta_credentials() {
	// check credentials
	if (
			memcmp(swc_data.wifi_sta_config.sta.ssid, swc_data.cfg_sta.sta_ssid, MAX_SSID_LEN) ||
			memcmp(swc_data.wifi_sta_config.sta.password, swc_data.cfg_sta.sta_password, MAX_PASSPHRASE_LEN)
	) {
		// credentials changed
		memcpy(swc_data.wifi_sta_config.sta.ssid, swc_data.cfg_sta.sta_ssid, sizeof(swc_data.wifi_sta_config.sta.ssid));

		if ( strlen(swc_data.cfg_sta.sta_password) > 0) {
			swc_data.wifi_sta_config.sta.threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD;
			memcpy(swc_data.wifi_sta_config.sta.password, swc_data.cfg_sta.sta_password, sizeof(swc_data.wifi_sta_config.sta.password));
		} else {
			swc_data.wifi_sta_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
			memset(swc_data.wifi_sta_config.sta.password, 0, sizeof(swc_data.wifi_sta_config.sta.password));
		}
		ESP_LOGI(TAG, "%s: new credentials copied", __func__);

		ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &swc_data.wifi_sta_config) );

		ESP_LOGI(TAG, "%s: new credentials activated", __func__);

		swc_data.retry_num= 0;
	}

}

/**
 * process an event, generate tasks if necessary
 */
static void swc_process_event(swc_queue_message_t *msg) {

	swc_event_t evt = msg->code;

	if ( !lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {
		ESP_LOGE(TAG, "%s: lock_wifi_connection_data failed, couldn't process event %d(%s)", __func__, evt, swc_event2text(evt));
		return;
	}

	// ********** START LOCKED SECTION **************************************************
	char *evtname = swc_event2text(evt);
	//wm_task_t task= wmt_none;


	// ********* STA events *******************

	switch(evt) {
	case APEVT_STA_STARTED:
		// STA interface started

		swc_data.sta_if_status = s_wifi_sta_started;
		swc_data.retry_num = 0;

		if ( strlen(swc_data.cfg_sta.sta_ssid)) {
			// new task: connect
			swc_add_task(wmt_connect);

			ESP_LOGI(TAG, "%s: %s, try to connect with ap SSID:%s, STA status:%s"
					, __func__
					, evtname
					, swc_data.cfg_sta.sta_ssid
					, wifi_status2text(swc_data.sta_if_status)
			);
		} else {
			ESP_LOGI(TAG, "%s: %s, no acces point configured, no connect, STA status:%s"
					, __func__
					, evtname
					, wifi_status2text(swc_data.sta_if_status)
			);
		}
		break;

	case APEVT_STA_STOPPED:
		// STA interface stopped

		swc_data.sta_if_status = s_wifi_sta_stopped;
		swc_data.retry_num = 0;
		// no task required

		ESP_LOGI(TAG, "%s: %s, STA status:%s"
				, __func__
				, evtname
				, wifi_status2text(swc_data.sta_if_status)
		);
		break;

	case APEVT_STA_CONNECTED:
		// happy path: connected to access point
		swc_stop_task(wmt_connect);

		swc_data.sta_connect_status = s_wifi_sta_connected;
		swc_data.retry_num = 0;

		char *apinfo="";
		if ( swc_data.ap_if_status != s_wifi_ap_stopped) {
			// AP not stopped, stop it
			swc_add_task(wmt_stop_ap);
			apinfo=" stop AP,";
		}

		ESP_LOGI(TAG, "%s: %s, connected with ap SSID:%s,%s STA status:%s/%s, AP: status:%s"
				, __func__
				, evtname
				, swc_data.cfg_sta.sta_ssid
				, apinfo
				, wifi_status2text(swc_data.sta_if_status)
				, wifi_status2text(swc_data.sta_connect_status)
				, wifi_status2text(swc_data.ap_if_status)
				//, swc_mode2text(wm_data.wm_mode)
		);
		break;

	case  APEVT_STA_DISCONNECTED:
		// connection lost
		// - connect failed
		// - accesspoint is gone,
		// - credentials changed
		// try reconnect if STA or APSTA is up

		swc_stop_task(wmt_connect); // XXX

		int reason = -1;
		{
			swc_task_data_t *disc_task = swc_stop_task(wmt_disconnect);
			if (disc_task) {
				reason  = disc_task->content.ival;
			}
		}
		swc_data.sta_connect_status = s_wifi_sta_disconnected;
		memset(&swc_data.sta_ip_info, 0, sizeof(swc_data.sta_ip_info));

//		// check and set credentials
//		swc_check_sta_credentials();

		//int reason = msg->param.ival;
		swc_data.sta_disconnect_reason = reason;

		bool tryit_again = true;
		switch (reason) {
		case 0:
		case WIFI_REASON_UNSPECIFIED: // from CMD
		case WIFI_REASON_NO_AP_FOUND:
		case WIFI_REASON_ASSOC_TOOMANY:
			// try it again
			break;
		default:
			// no further attempts
			tryit_again = false;
			break;
		}

		ESP_LOGI(TAG, "%s: %s, reason:%d, %s"
				, __func__
				, evtname
				, reason
				, (tryit_again?"try it again":"no further attempts, start AP")
		);

		// after max retries or not to try it again start AP if not up
		if (
				(!tryit_again || swc_data.retry_num >= swc_data.cfg_sta.max_connect_retries) &&
				swc_data.ap_if_status == s_wifi_ap_stopped
		) {

			swc_data.ap_if_status = s_wifi_ap_starting;

			// new task: start AP
			swc_add_task(wmt_start_ap);

			ESP_LOGI(TAG, "%s: %s, after %d retries, activate AP mode *******"
					, __func__, evtname, swc_data.retry_num);
		}

		if (strlen(swc_data.cfg_sta.sta_ssid)) {
			if ( tryit_again) {
				// if there's an STA ssid (always) try reconnect
				swc_data.retry_num++;
				// new task: (re)connect
				swc_add_task(wmt_connect);

				ESP_LOGI(TAG, "%s: %s retries:%d, try reconnect", __func__, evtname, swc_data.retry_num);
			}
		} else {
			// no credentials, start AP mode
			swc_add_task(wmt_start_ap);

		}
		break;

	// ********** AP events ******************

	case APEVT_AP_STARTED:
		// AP started (by task or by init)

		swc_stop_task(wmt_start_ap);

		swc_data.ap_if_status = s_wifi_ap_started;
		swc_data.ap_connection_count = 0;
		swc_data.retry_num = 0;

		break;

	case APEVT_AP_STOPPED:
		// AP stopped

		swc_stop_task(wmt_stop_ap);

		swc_data.ap_if_status = s_wifi_ap_stopped;
		swc_data.ap_connection_count = 0;
		//wm_data.scan_repeats = 0;
		swc_data.retry_num = 0;

		ESP_LOGI(TAG, "%s: %s, AP status:%s"
				,__func__
				, evtname
				, wifi_status2text(swc_data.ap_if_status)
		);
		break;

	case APEVT_AP_CONNECTED:
		// ap connect occurs without a task

		swc_data.ap_connection_count++;

		ESP_LOGI(TAG, "%s: %s, client connected to AP, connections:%d"
				,__func__
				, evtname
				, swc_data.ap_connection_count);
		break;

	case  APEVT_AP_DISCONNECTED:
		// AP disconnect occur without a task
		swc_data.ap_connection_count--;
		if (swc_data.ap_connection_count <=0) {
			swc_data.ap_connection_count = 0;
		}

		ESP_LOGI(TAG, "%s: %s, client disconnected from AP, connections:%d"
				,__func__
				, evtname
				, swc_data.ap_connection_count);
		break;

	// *********** WIFI scan events ***********************

	case APEVT_SCAN_FAILED:
		swc_stop_task(wmt_wifi_scan);

		ESP_LOGW(TAG, "%s: %s, start of wifi scan failed", __func__, evtname);

		break;

	case APEVT_SCAN_DONE:
		swc_stop_task(wmt_wifi_scan);

		// get the result of the scan
		// build AP list
		uint16_t ap_number = DEFAULT_SCAN_LIST_SIZE;
		wifi_ap_record_t ap_info[DEFAULT_SCAN_LIST_SIZE];
		uint16_t ap_count = 0;
		memset(ap_info, 0, sizeof(ap_info));

		esp_err_t rc;
		do {
			rc = esp_wifi_scan_get_ap_num(&ap_count);
			if ( rc != ESP_OK) {
				ESP_LOGE(TAG, "%s: %s, esp_wifi_scan_get_ap_num failed rc:%d(%s)", __func__, evtname, rc, esp_err_to_name(rc));
				break;
			}
			rc = esp_wifi_scan_get_ap_records(&ap_number, ap_info);
			if ( rc != ESP_OK) {
				ESP_LOGE(TAG, "%s: %s, esp_wifi_scan_get_ap_records failed rc:%d(%s)", __func__, evtname, rc, esp_err_to_name(rc));
				break;
			}

			if ( ap_array) {
				cJSON_Delete(ap_array);
				ap_array = NULL;
			}

			ap_array = cJSON_CreateArray();

			for (int i = 0; i < ap_number; i++) {
				ESP_LOGI(TAG, "%s: %s, SSID %s, RSSI %d, authmode %s, Channel %d"
						, __func__
						, evtname
						, ap_info[i].ssid
						, ap_info[i].rssi
						, auth_mode2text(ap_info[i].authmode)
						, ap_info[i].primary
				);
				cJSON *ap = cJSON_CreateObject();
				cJSON_AddItemToArray(ap_array, ap);

				cJSON_AddStringToObject(ap, "ssid", (const char*)ap_info[i].ssid);
				cJSON_AddNumberToObject(ap, "rssi", ap_info[i].rssi);
				cJSON_AddNumberToObject(ap, "chan", ap_info[i].primary);
				cJSON_AddStringToObject(ap, "auth", auth_mode2text(ap_info[i].authmode));
			}

		} while(0);

		ESP_LOGI(TAG, "%s: %s, Total APs scanned = %u, actual AP number ap_info holds = %u"
				, __func__
				, evtname
				, ap_count
				, ap_number
		);

		break;

		// ******** CMD bits **********************************

	case APEVT_CMD_SCAN_START:
		// trigger a new WIFI scan
		swc_add_task(wmt_wifi_scan);

		ESP_LOGI(TAG, "%s: %s, start wifi scan", __func__, evtname);

		break;

	case APEVT_CMD_RECONFIGURE:
		evtname = "CMD_RECONFIGURE";

		swc_data.retry_num = 0;
		esp_wifi_scan_stop();

		{
			swc_task_data_t *disc_task = swc_add_task(wmt_disconnect);
			if ( disc_task) {
				disc_task->content.ival = WIFI_REASON_UNSPECIFIED;
			} else {
				ESP_LOGE(TAG, "%s: couldn't add task %d", __func__, wmt_disconnect);
			}
		}
		ESP_LOGI(TAG, "%s: %s, reconfigure STA to ap SSID:%s, password:%s, status STA:%s, AP:%s"
				, __func__
				, evtname
				, swc_data.cfg_sta.sta_ssid
				, swc_data.cfg_sta.sta_password
				, wifi_status2text(swc_data.sta_if_status)
				, wifi_status2text(swc_data.ap_if_status)
		);
		break;

	case APEVT_CMD_AP_STOP:
		evtname="CMD_AP_STOP";
		// AP mode no longer required.

		if ( swc_data.ap_if_status == s_wifi_ap_started) {
			// new task: stop AP
			swc_add_task(wmt_stop_ap);
			ESP_LOGI(TAG, "%s: %s, stop AP"
					, __func__, evtname
			);
		} else {
			ESP_LOGI(TAG, "%s: CMD_AP_STOP, AP isn't started, status STA:%s, AP:%s"
					, __func__
					, wifi_status2text(swc_data.sta_if_status)
					, wifi_status2text(swc_data.ap_if_status)
			);
		}
		break;

	default:
		ESP_LOGE(TAG, "%s: unexpected event %d", __func__, evt);
	}

	unlock_wifi_connection_data();

}

static void swc_execute_task(swc_task_idx_t task) {

	if ( task < 0 || task >= wmt_max) {
		return; // out of range
	}

	swc_task_data_t *t = &swc_data.tasks[task];
	esp_err_t rc = ESP_OK;
	char *info="";

	char msginfo[64];
	snprintf(msginfo, sizeof(msginfo),"task:%d(%s)",task, swc_task2text(task));

	swc_queue_message_t newmsg={.code=0, .param.ptr = NULL};

	t->status = swcts_started;
	t->cycle = swc_get_cycle_for_task4check_run(task);
	t->is_triggered = false;

	switch(task){
	case wmt_start_ap:
		if ( swc_set_new_wifi_mode(WIFI_MODE_APSTA) == WIFI_MODE_NULL) {
			// no change, task finished now
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		};
		break;

	case wmt_stop_ap:
		if ( swc_set_new_wifi_mode(WIFI_MODE_STA) == WIFI_MODE_NULL){
			// no change, task finished now
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
		break;

	case wmt_connect:
		// check and set credentials
		swc_check_sta_credentials();

		if ( swc_data.sta_connect_status != s_wifi_sta_connected) {
			// esp_wifi_connect also returns ‘ESP_OK’ if a connection already exists
			// but no event is made
			rc = esp_wifi_connect();
		} else {
			info=", already connected";
			// ignored
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
		break;

	case wmt_disconnect:
		// esp_wifi_disconnect also returns ‘ESP_OK’ if it is already disconnected
		// but no event is made
		if ( swc_data.sta_connect_status == s_wifi_sta_connected) {
			info = ", disconnect";
			rc = esp_wifi_disconnect();
		} else {
			info=", already disconnected";
			newmsg.code = APEVT_STA_DISCONNECTED;
			swc_add_event(&newmsg);

			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
		break;

	case wmt_wifi_scan:
		rc = swc_start_wifi_scan();
		if ( rc != ESP_OK) {
			newmsg.code = APEVT_SCAN_FAILED;
			swc_add_event(&newmsg);
		}
		break;

	default:
		ESP_LOGE(TAG, "%s: TASK %d NYI", __func__, task);
		//active_task = wmt_none;
		t->status = swcts_waitfor_rearm;
		t->cycle = swc_get_cycle_for_task4rearm(task);
		rc = ESP_FAIL;
	}

	// some logging
	if ( t->status == swcts_started) {
		swc_data.active_task = task;
		if ( rc  == ESP_OK) {
			ESP_LOGI(TAG, "%s: NEW TASK, executed%s, %s"
					, __func__
					, info
					, msginfo
			);
		} else {
			ESP_LOGW(TAG, "%s: NEW TASK, execution failed, rc=%d(%s)%s, %s"
					, __func__
					, rc, esp_err_to_name(rc)
					, info
					, msginfo
			);
		}
	} else {
		// ignored
		ESP_LOGI(TAG, "%s: NEW TASK, ignored%s, %s"
				, __func__
				, info
				, msginfo
		);
	}

}

/**
 * process tasks
 * if there are is an active tasks, do not start another one
 */
static void swc_process_tasks() {

	EventBits_t bits = xEventGroupWaitBits(
			s_wifi_event_group,
			APEVT_TASKTIMER_TICK, // bits wait for
			pdTRUE, // clear on exit
			pdFALSE, // not wait for all bits
			pdMS_TO_TICKS(EVTGRPWAIT_TIMEOUT_MILLIES)
	);

	if ( !(bits & APEVT_TASKTIMER_TICK) ) {
		return;
	}

	if ( !lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {
		ESP_LOGE(TAG, "%s: lock_wifi_connection_data failed, couldn't process task:%d(%s)", __func__, bits, swc_task2text(bits));
		return;
	}

	char txt[256];
	memset(txt, 0, sizeof(txt));
	memset(swc_data.response_msg, 0, sizeof(swc_data.response_msg));

	// logging tasks
	char *tz="";
	for ( swc_task_idx_t task=0; task < wmt_max; task++) {
		swc_task_data_t *t=&swc_data.tasks[task];
		char tx[32];
		snprintf(tx,sizeof(tx)," %s/%s/%d/%c"
				, swc_task2text(task)
				, swc_task_status2text(t->status)
				, t->cycle
				, (t->is_triggered?'T':'-')
				);
		strlcat(txt, tx, sizeof(txt));
		if ( t->is_triggered) {
			snprintf(tx, sizeof(tx), "%s%s:%d"
					, tz
					, swc_task2text(task)
					, t->cycle
			);
			tz=",";
			strlcat(swc_data.response_msg, tx, sizeof(swc_data.response_msg));
		}
	}
	ESP_LOGI(TAG, "%s:%s", __func__, txt);

	if ( !strlen(swc_data.response_msg))
		strlcpy(swc_data.response_msg, "OK",sizeof(swc_data.response_msg));

	// End of logging -------

	// processing tasks
	if ( swc_data.active_task != wmt_none) {
		if ( swc_data.active_task < 0 || swc_data.active_task > wmt_max) {
			ESP_LOGE(TAG, "%s: unexpected active task %d", __func__, swc_data.active_task);
			return;
		}
		swc_task_data_t *t=&swc_data.tasks[swc_data.active_task];

		ESP_LOGI(TAG, "%s: process active task:%s, cycle:%d"
				,__func__
				, swc_task2text(swc_data.active_task)
				, t->cycle
				);

		switch (t->status) {
		case swcts_started:
			if ( t->cycle == 0) {
				// not completed within a reasonable time
				ESP_LOGW(TAG, "%s: active task:%s, status:%s, not completed within a reasonable time, canceled"
						,__func__
						, swc_task2text(swc_data.active_task)
						, swc_task_status2text(t->status)
						);
				t->cycle = swc_get_cycle_for_task4rearm(swc_data.active_task);
				t->status = t->cycle == 0 ? swcts_idle: swcts_waitfor_rearm;
				swc_data.active_task = wmt_none;
			} else {
				(t->cycle)--;
			}
			break;
		default:
			ESP_LOGE(TAG, "%s: unexpected task status %d", __func__, t->status);
			break;

		}
	} else {
		// no active task, look for a new one

		swc_task_idx_t task_to_start = wmt_none;

		for ( swc_task_idx_t task=0; task < wmt_max; task++) {
			swc_task_data_t *t=&swc_data.tasks[task];

			switch (t->status) {
			case swcts_idle: // nothing to do
				break;

			case swcts_triggered:
				if ( t->cycle == 0) {
					// Start task
					if (task_to_start == wmt_none)
						task_to_start = task;
				} else {
					(t->cycle)--;
				}
				break;

			case swcts_waitfor_rearm:
				if ( t->cycle == 0) {
					if ( t->is_triggered) {
						// restart task
						if (task_to_start == wmt_none)
							task_to_start = task;
					} else {
						t->status = swcts_idle;
						ESP_LOGI(TAG, "%s: task:%s, rearmed, status:%s"
								, __func__
								, swc_task2text(task)
								, swc_task_status2text(t->status)
						);
					}
				} else {
					(t->cycle)--;
				}
				break;

			default:
				ESP_LOGE(TAG, "%s: unexpected task status %d", __func__, t->status);
				break;
			}

		} // for

		if ( task_to_start != wmt_none) {

			swc_execute_task(task_to_start);

			swc_task_data_t *t=&swc_data.tasks[task_to_start];

			ESP_LOGI(TAG, "%s: task:%s, started, status:%s, cycles:%d"
					, __func__
					, swc_task2text(task_to_start)
					, swc_task_status2text(t->status)
					, t->cycle
			);
		}

	}

	// Stop timer if there are no active tasks
	int cnt_tasks=0;
	for ( swc_task_idx_t task=0; task < wmt_max; task++) {
		swc_task_data_t *t=&swc_data.tasks[task];
		if ( t->status == swcts_idle)
			continue;
		cnt_tasks++;
	}

	if ( cnt_tasks==0) {
		// Stop timer
		xTimerStop( timer4tasktimer_tick, (TickType_t) 0 );
		ESP_LOGI(TAG, "%s: no active tasks, task timer stopped", __func__);

		strlcpy(swc_data.response_msg, "OK",sizeof(swc_data.response_msg));

	}

	unlock_wifi_connection_data();
}

/************************************
 *
 * main task for networking
 *
 ***********************************/
static void swc_main_task(void* arg) {
	ESP_LOGI(TAG, "%s: start", __func__);


	// *****************  start network service main loop ****************************

	swc_queue_message_t evt;

	while(1) {

		// wait for event
		BaseType_t rcq = xQueueReceive( wm_event_queue, &evt, pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));

		if( rcq == pdTRUE ) {
			// has event
			swc_process_event(&evt);
		}

		swc_process_tasks();

	} // while
}

/**
 * overwrite config ( default or got from storage)
 * /
esp_err_t set_wifi_connection_data(swc_config_t *config) {
	memset(&swc_data, 0, sizeof(swc_data));

	memcpy(&swc_data.cfg, config, sizeof(swc_data.cfg));

//	strlcpy(swc_data.cfg.ap_ssid, (config->ap_ssid? config->ap_ssid:"esp32"), sizeof(swc_data.cfg.ap_ssid));
//	strlcpy(swc_data.cfg.ap_password,(config->ap_password ? config->ap_password : "esp32pass"), sizeof(swc_data.cfg.ap_password));
//	swc_data.cfg.ap_channel = config->ap_channel;
//
//	strlcpy(swc_data.url, HTTP_URL_WIFI_MANAGER_ROOT, sizeof(swc_data.url));
//	strlcat(swc_data.url, (config->url ? config->url :"wm.html"), sizeof(swc_data.url));
//
//	strlcpy(swc_data.jsonroot, HTTP_URL_WIFI_MANAGER_ROOT, sizeof(swc_data.jsonroot));
//	strlcat(swc_data.jsonroot, (config->jsonroot ? config->jsonroot :"wm"), sizeof(swc_data.jsonroot));
//
//	strlcpy(swc_data.hostname, (config->hostname? config->hostname: "donkey"), sizeof(swc_data.hostname));

	// TODO from storage!!
	//strlcpy(wm_data.sta_ssid, "XXXX", sizeof(wm_data.sta_ssid));
	//strlcpy(wm_data.sta_passwd, "YYYYYYYY", sizeof(wm_data.sta_passwd));

	ESP_LOGI(TAG, "%s: AP:%s/%s/%d, STA:%s/%s, hostname:%s, url:%s, jsonroot:%s"
			, __func__
			, swc_data.cfg_ap.ap_ssid
			, swc_data.cfg_ap.ap_password
			, swc_data.cfg_ap.ap_channel
			, swc_data.cfg_sta.sta_ssid
			, swc_data.cfg_sta.sta_password
			, swc_data.cfg_sys.hostname
			, swc_data.cfg_sys.url
			, swc_data.cfg_sys.jsonroot
	);
	return ESP_OK;
}
// */


/**
 * Initialize Simple Wifi Core
 */
esp_err_t init_simple_wifi_core() {
	esp_err_t rc = ESP_OK;
	ESP_LOGI(TAG, "%s: start, ", __func__);

	// load config from storage,
	// if the configuration does not exist, create one with default values
	swc_read_config();

	// create system resources first before creating main task
	timer4tasktimer_tick = xTimerCreate(
			NULL,
			pdMS_TO_TICKS(TIMER4TASKTIMER_TICK_TIME),
			pdTRUE,
			( void * ) 0,
			swc_cb_tasktimer_tick);

	wifi_connection_data_mutex = xSemaphoreCreateMutex();
    s_wifi_event_group = xEventGroupCreate();
	//wm_task_queue = xQueueCreate( DEFAULT_QUEUE_SIZE, sizeof( swc_queue_message_t) );
	wm_event_queue = xQueueCreate( DEFAULT_QUEUE_SIZE, sizeof( swc_queue_message_t) );

    // **** Init configuration ****
	//rc = set_wifi_connection_data(config);

	// reset tasks
	memset(&swc_data.tasks, 0, sizeof(swc_data.tasks));
	swc_data.active_task = wmt_none;

	strlcpy(swc_data.response_msg, "OK", sizeof(swc_data.response_msg));

	swc_config_ap_t  *cfg_ap  = &swc_data.cfg_ap;
	swc_config_sta_t *cfg_sta = &swc_data.cfg_sta;
	swc_config_sys_t *cfg_sys = &swc_data.cfg_sys;

	// **** Initialize interfaces ****

	swc_data.esp_netif_sta = esp_netif_create_default_wifi_sta();

	// set hostname before interface comes up
	if ( strlen(cfg_sys->hostname))
		ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_hostname(swc_data.esp_netif_sta, cfg_sys->hostname));

	swc_data.esp_netif_ap = esp_netif_create_default_wifi_ap();

	// default wifi config, set storage to RAM, has to retrieve from other storage ...
	wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
	ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));
	ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

	// Register Event handler (WIFI + IP)
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
			WIFI_EVENT,
			ESP_EVENT_ANY_ID,
			&swc_wifi_event_handler,
			NULL,
			NULL));
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
			IP_EVENT,
			ESP_EVENT_ANY_ID,
			&swc_wifi_event_handler,
			NULL,
			NULL));

	// **** Initialize AP *************************************
	// TODO set bandwith, hidden flag
	swc_data.wifi_ap_config.ap.channel = cfg_ap->ap_channel; //ESP_AP_WIFI_CHANNEL;
	swc_data.wifi_ap_config.ap.max_connection = cfg_ap->max_connection;
	swc_data.wifi_ap_config.ap.pmf_cfg.required = false;

	// set AP SSID
	memcpy(swc_data.wifi_ap_config.ap.ssid, cfg_ap->ap_ssid, sizeof(swc_data.wifi_ap_config.ap.ssid));
	swc_data.wifi_ap_config.ap.ssid_len = strlen(cfg_ap->ap_ssid);

	// set AP connect credentials
	if ( strlen(cfg_ap->ap_password) < WPA2_MINIMUM_PASSWORD_LENGTH ){
		swc_data.wifi_ap_config.ap.authmode = WIFI_AUTH_OPEN;
		memset( swc_data.wifi_ap_config.ap.password, 0, sizeof(swc_data.wifi_ap_config.ap.password) );

	} else {
		swc_data.wifi_ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
		memcpy(swc_data.wifi_ap_config.ap.password, cfg_ap->ap_password, sizeof(swc_data.wifi_ap_config.ap.password));
	}

	// DHCP AP configuration
	esp_netif_dhcps_stop(swc_data.esp_netif_ap); // DHCP client/server must be stopped before setting new IP information.
	esp_netif_ip_info_t ap_ip_info;
	memset(&ap_ip_info, 0, sizeof(ap_ip_info));
	inet_pton(AF_INET, DEFAULT_AP_IP, &ap_ip_info.ip);
	inet_pton(AF_INET, DEFAULT_AP_GATEWAY, &ap_ip_info.gw);
	inet_pton(AF_INET, DEFAULT_AP_NETMASK, &ap_ip_info.netmask);
	ESP_ERROR_CHECK(esp_netif_set_ip_info(swc_data.esp_netif_ap, &ap_ip_info));
	ESP_ERROR_CHECK(esp_netif_dhcps_start(swc_data.esp_netif_ap));

	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &swc_data.wifi_ap_config));
	//TODO ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, wifi_settings.ap_bandwidth));
	//TODO ESP_ERROR_CHECK(esp_wifi_set_ps(wifi_settings.sta_power_save));

	ESP_LOGI(TAG, "%s: AP config finished. SSID:'%s' password:'%s' channel:%hhu",
			__func__
			, cfg_ap->ap_ssid
			, cfg_ap->ap_password
			, cfg_ap->ap_channel
	);


	// ****** Initialize STA ******************************************

	swc_data.wifi_sta_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
	swc_data.wifi_sta_config.sta.failure_retry_cnt = cfg_sta->max_failure_retry_cnt;
	// Authmode threshold resets to WPA2 as default if auth mode threshold equals WIFI_AUTH_OPEN
	// and password matches WPA2 standards (password len => 8).
	// If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
	// to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
	// WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
	swc_data.wifi_sta_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;


	memcpy(swc_data.wifi_sta_config.sta.ssid, cfg_sta->sta_ssid, sizeof(swc_data.wifi_sta_config.sta.ssid));

	if ( strlen(cfg_sta->sta_password) >= 8) {
		swc_data.wifi_sta_config.sta.threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD;
		memcpy(swc_data.wifi_sta_config.sta.password, cfg_sta->sta_password, sizeof(swc_data.wifi_sta_config.sta.password));
	} else {
		swc_data.wifi_sta_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
		memset(swc_data.wifi_sta_config.sta.password, 0, sizeof(swc_data.wifi_sta_config.sta.password));

	}

	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &swc_data.wifi_sta_config) );

	// decide processing mode
	wifi_mode_t wifi_mode = WIFI_MODE_NULL;

	if (strlen(cfg_sta->sta_ssid)) {
		// with configured SSID start STA interface only,
		// it's not necessary to bring the AP up for now
		// try to connect
		wifi_mode = WIFI_MODE_STA;
		swc_data.ap_if_status = s_wifi_ap_stopped;
		swc_data.sta_if_status = s_wifi_sta_starting;

	} else {
		// without a configured SSID we need the AP interface on start (STA is needed for WIFI scan)
		// but mode is AP only
		wifi_mode = WIFI_MODE_APSTA;
		swc_data.ap_if_status = s_wifi_ap_starting;
		swc_data.sta_if_status = s_wifi_sta_not_configured;
	}

	ESP_LOGI(TAG, "%s: STA config finished. SSID:'%s' password:'%s', max_connect_retries:%d, max_failure_retry_cnt:%d"
			, __func__
			, swc_data.wifi_sta_config.sta.ssid
			, swc_data.wifi_sta_config.sta.password
			, swc_data.cfg_sta.max_connect_retries
			, swc_data.cfg_sta.max_failure_retry_cnt
	);

	ESP_LOGI(TAG, "%s: SYS config, url:'%s', jsonroot:'%s', hostname:'%s'"
			, __func__
			, swc_data.cfg_sys.url
			, swc_data.cfg_sys.jsonroot
			, swc_data.cfg_sys.hostname
	);

	// ***** Start WiFi ***************************************
	ESP_LOGI(TAG,"%s: start wifi with mode %s, status AP:%s, STA:%s"
			, __func__
			, wifi_mode2text(wifi_mode)
			, wifi_status2text(swc_data.ap_if_status)
			, wifi_status2text(swc_data.sta_if_status)

	);
	//ESP_ERROR_CHECK(esp_wifi_set_mode(wm_data.wifi_mode));
	ESP_ERROR_CHECK(esp_wifi_set_mode(wifi_mode));

	ESP_ERROR_CHECK(esp_wifi_start());

	const uint32_t sz_stack = 8192;//4096; //2048;
	TaskHandle_t xTaskHandle=NULL;

	// Start the task
	xTaskCreate(&swc_main_task, "wifimanager", sz_stack, (void*) NULL, 0, &xTaskHandle);

	return rc;

}


/**
 * Reconfigure STA configuration with new SSID and password
 */
static esp_err_t swc_reconfigure_wifi_sta(char *ssid, char *password) {

	if ( lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)) {

		// changed?
		if (
				strcmp(swc_data.cfg_sta.sta_ssid, NVL(ssid,"")) ||
				strcmp(swc_data.cfg_sta.sta_password, NVL(password,""))
		) {
			ESP_LOGI(TAG, "%s: ssid:'%s' password:'%s', changed, store it", __func__, NVL(ssid,""), NVL(password,""));

			strlcpy(swc_data.cfg_sta.sta_ssid, (ssid?ssid:""), sizeof(swc_data.cfg_sta.sta_ssid));
			strlcpy(swc_data.cfg_sta.sta_password, (password?password:""), sizeof(swc_data.cfg_sta.sta_password));

			swc_store_config();
		} else {
			ESP_LOGI(TAG, "%s: ssid:'%s' password:'%s', no changes", __func__, NVL(ssid,""), NVL(password,""));
		}

		unlock_wifi_connection_data();

		swc_queue_message_t msg={.code=APEVT_CMD_RECONFIGURE, .param.ptr=NULL};
		swc_add_event(&msg);

	} else {
		return ESP_FAIL;
	}

	return ESP_OK;

}
/**
 * for showing access point list
 */
static void swc_trigger_start_wifi_scan() {
	ESP_LOGI(TAG, "%s: triggered", __func__);
	//xEventGroupSetBits(s_wifi_event_group, APEVT_CMD_SCAN_START);
	swc_queue_message_t msg={.code=APEVT_CMD_SCAN_START, .param.ptr=NULL};
	swc_add_event(&msg);
}

/**
 * set new mode
 * "sta" : set mode to STA to cancel AP mode
 */
static void swc_trigger_new_mode(char *mode) {
	ESP_LOGI(TAG, "%s: triggered, mode:'%s'", __func__, (mode?mode:""));
	if ( mode && !strcasecmp(mode,"sta")) {
		//xEventGroupSetBits(s_wifi_event_group, APEVT_CMD_AP_STOP);
		swc_queue_message_t msg={.code=APEVT_CMD_AP_STOP, .param.ptr=NULL};
		swc_add_event(&msg);
	} else {
		ESP_LOGW(TAG,"%s: unexpected mode '%s'", __func__, (mode?mode:""));
	}
}

/**
 * caller should use (un)lock_wifi_connection
 */
cJSON* swc_get_ap_list_json() {

	return ap_array;
}

// ************** HTTP functions ***************************************

static esp_err_t swc_get_handler_ap_status_json(httpd_req_t *req, bool include_ap_list) {

	httpd_resp_set_status(req, HTTPD_200);
	httpd_resp_set_type(req, HTTPD_TYPE_JSON);
	httpd_resp_set_hdr(req, HTTP_CACHE_CONTROL_HEADER, HTTP_CACHE_CONTROL_DATA);
	httpd_resp_set_hdr(req, HTTP_PRAGME_HEADER, HTTP_PRAGME_DATA);

	cJSON *jmain = cJSON_CreateObject();

	cJSON *jsta = cJSON_CreateObject();
	cJSON_AddItemToObject(jmain, "sta", jsta);


	cJSON *jsystem = cJSON_CreateObject();
	cJSON_AddItemToObject(jmain, "sys", jsystem);

	swc_connection_data_t swc_data;
	get_wifi_connection_data(&swc_data);

	// STA
	cJSON_AddStringToObject(jsta, "ssid", (const char*)swc_data.cfg_sta.sta_ssid);
	//cJSON_AddStringToObject(jsta, "pw", (const char*)wifi_connection_data.sta_passwd);

	cJSON_AddStringToObject(jsta, "if_status", (const char*)wifi_status2text(swc_data.sta_if_status));
	cJSON_AddStringToObject(jsta, "conn_status", (const char*)wifi_status2text(swc_data.sta_connect_status));
	cJSON_AddNumberToObject(jsta, "disconnect_reason", swc_data.sta_disconnect_reason);

	char txt[64];
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&swc_data.sta_ip_info.ip));
	cJSON_AddStringToObject(jsta, "ip", (const char*)txt);
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&swc_data.sta_ip_info.netmask));
	cJSON_AddStringToObject(jsta, "netmask", (const char*)txt);
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&swc_data.sta_ip_info.gw));
	cJSON_AddStringToObject(jsta, "gw", (const char*)txt);

	// AP
	cJSON *jap = cJSON_CreateObject();
	cJSON_AddItemToObject(jmain, "ap", jap);

	cJSON_AddStringToObject(jap, "ssid", (const char*)swc_data.cfg_ap.ap_ssid);
	//cJSON_AddStringToObject(jap, "pw", (const char*)wifi_connection_data.ap_passwd);
	cJSON_AddStringToObject(jap, "status", (const char*)wifi_status2text(swc_data.ap_if_status));
	cJSON_AddStringToObject(jap, "ip", (const char*)DEFAULT_AP_IP);
	cJSON_AddStringToObject(jap, "netmask", (const char*)DEFAULT_AP_NETMASK);
	cJSON_AddStringToObject(jap, "gw", (const char*)DEFAULT_AP_GATEWAY);

	// System
	cJSON_AddNumberToObject(jsystem, "free_heap_size",esp_get_free_heap_size());
	cJSON_AddNumberToObject(jsystem, "minimum_free_heap_size",esp_get_minimum_free_heap_size());

    const esp_app_desc_t *app_desc = esp_app_get_description();
	cJSON_AddStringToObject(jsystem, "version", (const char*)app_desc->version);
    cJSON_AddStringToObject(jsystem, "compile_date", app_desc->date);
    cJSON_AddStringToObject(jsystem, "compile_time", app_desc->time);


	strlcpy(txt, swc_data.response_msg, sizeof(txt));

	// optional Scan Wifi Result as 'aplist'
	if ( include_ap_list) {
		swc_trigger_start_wifi_scan();

		if(lock_wifi_connection_data(SEM_TAKE_WAIT_MILLIES)){

			cJSON *ap_array = swc_get_ap_list_json();
			cJSON_AddItemReferenceToObject(jmain, "aplist", ap_array);

			unlock_wifi_connection_data();

		} else {
			strlcpy(txt, "Internal Error", sizeof(txt));
		}
	}
	cJSON_AddStringToObject(jmain, "result", (const char*)txt);

	char *ap_buf = cJSON_PrintUnformatted(jmain);

	httpd_resp_send(req, ap_buf, strlen(ap_buf));

	cJSON_Delete(jmain);

	free(ap_buf);

	return ESP_OK;
}

static esp_err_t swc_get_handler_store_html(httpd_req_t *req) {
	const size_t param_len=64;
	char param[param_len];

	char *param_keys[]={"ssid","pw","mode", NULL};

	char *ssid = NULL;
	char *pw = NULL;
	char *mode = NULL;

	char*  buf;
	size_t buf_len;
	buf_len = httpd_req_get_url_query_len(req) + 1;
	if (buf_len > 1) {

		buf = calloc(buf_len, sizeof(char));
		if ( !buf) { ESP_LOGE( TAG, "%s: buffer alloc failed", __func__); return ESP_FAIL;}

		if (httpd_req_get_url_query_str(req, buf, buf_len) == ESP_OK) {

			ESP_LOGI(TAG, "%s: Found URL query => '%s'",__func__,  buf);

			for ( int i=0; param_keys[i]; i++) {
				char *param_key = param_keys[i];
				if (httpd_query_key_value(buf, param_key, param, param_len) != ESP_OK) {
					continue; // isn't the wanted key
				}
				ESP_LOGI(TAG, "%s: Found URL query parameter => %s=%s", __func__, param_key, param);

				// decode the parameter, alloc dec_param, has to be freed
				char *dec_param = url_decode(param);
				ESP_LOGI(TAG, "%s: Decoded query parameter for %s = '%s'", __func__, param_key, dec_param);

				switch(i) {
				case 0: // ssid
					ssid = dec_param;
					break;
				case 1: // pw
					pw = dec_param;
					break;
				case 2: // mode
					mode = dec_param;
					break;
				}
			}
		}
		free(buf);

	}

	ESP_LOGI(TAG,"%s: ssid:'%s', pw:'%s', mode:'%s'", __func__, (ssid?ssid:""), (pw?pw:""), (mode?mode:""));

	esp_err_t rc = ESP_OK;
	if ( ssid ) {
		//try to connect
		rc = swc_reconfigure_wifi_sta(ssid, pw);
		ESP_LOGI(TAG, "%s: reconfigure_wifi_sta finished rc=%d(%s)", __func__, rc, esp_err_to_name(rc));
	}

	if ( mode) {
		swc_trigger_new_mode(mode);
		ESP_LOGI(TAG, "%s: trigger_new_mode '%s' done", __func__, (mode?mode:""));
	}

	ESP_LOGI(TAG, "%s: ap_wifi_connect finished ssid: %s, password: %s", __func__, ssid, (pw?pw:""));


	httpd_resp_set_status(req, HTTPD_200);
	httpd_resp_set_type(req, HTTPD_TYPE_TEXT);
	httpd_resp_set_hdr(req, HTTP_CACHE_CONTROL_HEADER, HTTP_CACHE_CONTROL_DATA);
	httpd_resp_set_hdr(req, HTTP_PRAGME_HEADER, HTTP_PRAGME_DATA);
	httpd_resp_send(req, (rc == ESP_OK ? "SUCCESS\n" : "FAILED\n"), HTTPD_RESP_USE_STRLEN);

	// free memory
	if ( ssid)
		free(ssid);
	if (pw)
		free(pw);
	if ( mode)
		free(mode);

	//unlock_wifi_connection_data();
	return ESP_OK;

}

static esp_err_t swc_get_handler_wifi_html(httpd_req_t *req) {

	httpd_resp_set_hdr(req, HTTP_CACHE_CONTROL_HEADER, HTTP_CACHE_CONTROL_DATA);
	httpd_resp_set_type(req, "text/html");

	size_t len= wifi_html_end - wifi_html_start;
	const char *s_search="XXXX";
	const size_t l_search=strlen(s_search);

	char *s = strnstr((char*)wifi_html_start, s_search, len);

	if ( s) {
		// send bytes before found pattern
		len = s - (char*)wifi_html_start;
		httpd_resp_send_chunk(req, (char*)wifi_html_start, len);
		// send replacement
		httpd_resp_send_chunk(req, swc_data.cfg_sys.jsonroot, strlen(swc_data.cfg_sys.jsonroot));
		// send the remains after found pattern
		s+=l_search;
		httpd_resp_send_chunk(req, s, (char*)wifi_html_end - s);
		// finish chunks
		httpd_resp_send_chunk(req, NULL, 0);

	} else {
		// internal error: pattern notr found
		ESP_LOGE(TAG,"%s: string '%s' not found in wifi_html_XXX", __func__, s_search);
		httpd_resp_send(req, (char*)wifi_html_start, wifi_html_end - wifi_html_start);
	}
	return ESP_OK;
}

bool swc_get_handler(httpd_req_t *req) {


	if(strstr(req->uri, swc_data.cfg_sys.jsonroot) == req->uri) {
		ESP_LOGI(TAG,"%s: jsonroot '%s' detected", __func__, swc_data.cfg_sys.jsonroot);

		// xx_ap.json, xx_status.json or xx_store.html, with xx_ : jsonroot
		char *urls[]={HTTP_URL_WIFI_MANAGER_AP, HTTP_URL_WIFI_MANAGER_STATUS, HTTP_URL_WIFI_MANAGER_STORE, NULL };
		int i=0;
		for (i=0; urls[i]; i++) {
			char url[LEN_SWC_URL];
			strlcpy(url, swc_data.cfg_sys.jsonroot, sizeof(url));
			strlcat(url, urls[i], sizeof(url));
			if ( strstr(req->uri, url) == req->uri) {

				switch (i) {
				case 0: // xx_ap.json
					swc_get_handler_ap_status_json(req, true);
					break;
				case 1: // xx_status.json
					swc_get_handler_ap_status_json(req, false);
					break;
				case 2: // xx_store.html
					swc_get_handler_store_html(req);
					break;
				default:
					ESP_LOGI(TAG,"%s: url %s NYI", __func__, req->uri);
					return false;
				}
				break;
			} // if
		} // for

		if ( urls[i] == NULL) {
			ESP_LOGI(TAG,"%s: url %s isn't for simple wifi core", __func__, req->uri);
			return false;
		}

	} else if ( strcmp(req->uri, swc_data.cfg_sys.url) == 0) {
		// wifi manager main page
		ESP_LOGI(TAG,"%s: simple wifi core url '%s' detected", __func__, swc_data.cfg_sys.url);
		swc_get_handler_wifi_html(req);

	} else {

		ESP_LOGI(TAG,"%s: url %s not for simple wifi core", __func__, req->uri);
		return false; // uri doesn't belong to the wifi manager
	}
	return true; // uri belongs to wifi manager and has been processed

}

// ****************** Storage Functions *****************************************
esp_err_t swc_erase_config() {
	nvs_handle handle;
	esp_err_t rc;

	rc = nvs_open(SWC_STORAGE_NAME_SPACE, NVS_READWRITE, &handle);

	if (rc != ESP_OK) {
		ESP_LOGE(TAG, "%s: nvs_open failed, namespace:'%s', rc:%d(%s)"
				, __func__
				, SWC_STORAGE_NAME_SPACE
				, rc, esp_err_to_name(rc)
		);
		return rc;
	}

	nvs_erase_all(handle);

	nvs_close(handle);

	ESP_LOGI(TAG, "%s: erase namespace:'%s', success", __func__, SWC_STORAGE_NAME_SPACE);

	return ESP_OK;
}
/**
 * retrieve an item
 * return
 *    true - data retrieved from storage
 *    false - data not found or size doesn't match, keep content
 */
static bool swc_read_config_blob(nvs_handle handle, char *name, void *dest, size_t sz_dest) {
	esp_err_t rc = ESP_OK;

	size_t sz = 0;

	do {
		rc = nvs_get_blob(handle, name, NULL, &sz);
		if ( rc != ESP_OK) {
			ESP_LOGW(TAG, "%s: item:'%s', not found", __func__, name);
			break;
		}

		if ( sz != sz_dest ) {
			ESP_LOGE(TAG, "%s: item:'%s', size differs, stored:%d, requested:%d, ", __func__, name, sz, sz_dest);
			break;
		}

		rc = nvs_get_blob(handle, name, dest, &sz);
		if ( rc != ESP_OK) {
			ESP_LOGE(TAG, "%s: item:'%s', nvs_get_blob failed rc=%d(%s)", __func__, name, rc, esp_err_to_name(rc));
			break;
		}

		ESP_LOGI(TAG, "%s: item:'%s', successfully retrieved", __func__, name);

	} while(0);

	return rc == ESP_OK ? true : false;
}


/**
 * store an item
 * return
 *   true - content changed and saved
 *   false - no changes or error
 */
static bool swc_store_config_blob(nvs_handle handle, char *name, void *blob, size_t sz_blob) {
	esp_err_t rc = ESP_OK;
	bool res = false;

	void *ptr=calloc(sz_blob, sizeof(char));

	do {
		bool res = swc_read_config_blob(handle, name, ptr, sz_blob);
		if (res) {
			// item exists
			if ( !memcmp(ptr, blob, sz_blob)) {
				ESP_LOGI(TAG, "%s: item:'%s', not changed", __func__, name);
				break; // no changes
			}
		}

		// item doen't exist or is changed
		ESP_LOGI(TAG, "%s: item:'%s', is changed (or doesn't exist), storage needed", __func__, name);

		rc = nvs_set_blob(handle, name, blob, sz_blob);
		if ( rc != ESP_OK) {
			ESP_LOGI(TAG, "%s: item:'%s', nvs_set_blob failed, rc:%d(%s)", __func__, name, rc, esp_err_to_name(rc));
			break;
		}

		ESP_LOGI(TAG, "%s: item:'%s', storage done", __func__, name);
		res = true;

	} while(0);

	free(ptr);

	return res;
}

/**
 * stores the swc_data content into storage
 */
static esp_err_t swc_store_config() {
	esp_err_t rc = ESP_OK;

	ESP_LOGI(TAG, "%s: start", __func__);

	nvs_handle handle;
	bool nvs_commit_needed = false;

	rc = nvs_open(SWC_STORAGE_NAME_SPACE, NVS_READWRITE, &handle);
	if (rc != ESP_OK) {
		ESP_LOGE(TAG, "%s: nvs_open failed, namespace:'%s', rc:%d(%s)"
				, __func__
				, SWC_STORAGE_NAME_SPACE
				, rc, esp_err_to_name(rc)
		);
		return rc;
	}

	// store config as blobs
	nvs_commit_needed |= swc_store_config_blob(handle, SWC_STORAGE_NAME_CFG_AP,  &swc_data.cfg_ap,  sizeof(swc_data.cfg_ap));
	nvs_commit_needed |= swc_store_config_blob(handle, SWC_STORAGE_NAME_CFG_STA, &swc_data.cfg_sta, sizeof(swc_data.cfg_sta));
	nvs_commit_needed |= swc_store_config_blob(handle, SWC_STORAGE_NAME_CFG_SYS, &swc_data.cfg_sys, sizeof(swc_data.cfg_sys));

	if (nvs_commit_needed) {
		nvs_commit(handle);
		ESP_LOGI(TAG, "%s: changes committed", __func__);
	} else {
		ESP_LOGI(TAG, "%s: no changes", __func__);
	}

	nvs_close(handle);

	return ESP_OK;
}


static esp_err_t swc_read_config() {
	esp_err_t rc = ESP_OK;

	enum storage_t {
		store_none,
		store_ap = 0x01,
		store_sta = 0x02,
		store_sys = 0x04,
	} ;

	enum storage_t storage = store_none;
	nvs_handle handle;

	rc = nvs_open(SWC_STORAGE_NAME_SPACE, NVS_READWRITE, &handle);
	if (rc != ESP_OK){
		ESP_LOGE(TAG, "%s: nvs_open failed, namespace:'%s', rc:%d(%s)"
				, __func__
				, SWC_STORAGE_NAME_SPACE
				, rc, esp_err_to_name(rc)
		);
		return rc;
	}

	swc_config_ap_t cfg_ap = {
			.ap_ssid = DEFAULT_AP_SSID,
			.ap_password = DEFAULT_AP_PASSWORD,
			.ap_channel = DEFAULT_AP_CHANNEL,
			.ap_ssid_hidden = 0,
			.ap_bandwidth = DEFAULT_AP_BANDWIDTH,
			.max_connection = DEFAULT_AP_MAX_CONNECTIONS,
	};
	if (!swc_read_config_blob(handle, SWC_STORAGE_NAME_CFG_AP, &cfg_ap, sizeof(cfg_ap))) {
		storage |= store_ap;
	}

	swc_config_sta_t cfg_sta = {
			.sta_ssid = "",
			.sta_password = "",
			.sta_has_static_ip = false,
			.max_connect_retries = DEFAULT_STA_MAX_CONNECT_RETRIES,
			.max_failure_retry_cnt = DEFAULT_STA_MAX_FAILURE_RETRY_CNT,
	};
	if (!swc_read_config_blob(handle, SWC_STORAGE_NAME_CFG_STA, &cfg_sta, sizeof(cfg_sta))) {
		storage |= store_sta;
	}

	swc_config_sys_t cfg_sys = {

			.hostname = DEFAULT_AP_SSID,
			.url = DEFAULT_SWC_URL,
			.jsonroot = DEFAULT_JSON_ROOT,
	};
	if (!swc_read_config_blob(handle, SWC_STORAGE_NAME_CFG_SYS, &cfg_sys, sizeof(cfg_sys))) {
		storage |= store_sys;
	}

	nvs_close(handle);

	memcpy(&swc_data.cfg_ap, &cfg_ap, sizeof(swc_data.cfg_ap));
	memcpy(&swc_data.cfg_sta, &cfg_sta, sizeof(swc_data.cfg_sta));
	memcpy(&swc_data.cfg_sys, &cfg_sys, sizeof(swc_data.cfg_sys));

	// store the items because they doesn't exist or the size is changed
	if ( storage) {

		// reopen storage
		rc = nvs_open(SWC_STORAGE_NAME_SPACE, NVS_READWRITE, &handle);
		if (rc != ESP_OK){
			return rc;
		}

		if ( storage & store_ap) {
			ESP_LOGI(TAG, "%s: storage AP needed", __func__);
			rc = nvs_set_blob(handle, SWC_STORAGE_NAME_CFG_AP, &cfg_ap, sizeof(cfg_ap));

		}
		if ( storage & store_sta) {
			ESP_LOGI(TAG, "%s: storage STA needed", __func__);
			rc = nvs_set_blob(handle, SWC_STORAGE_NAME_CFG_STA, &cfg_sta, sizeof(cfg_sta));
		}
		if ( storage & store_sys) {
			ESP_LOGI(TAG, "%s: storage SYS needed", __func__);
			rc = nvs_set_blob(handle, SWC_STORAGE_NAME_CFG_SYS, &cfg_sys, sizeof(cfg_sys));
		}

		rc = nvs_commit(handle);
		if ( rc != ESP_OK) {
			ESP_LOGE(TAG, "%s: nvs_commit failed, rc=%d(%s)", __func__, rc, esp_err_to_name(rc));
			return rc;
		}

		nvs_close(handle);

	} else {
		ESP_LOGI(TAG, "%s: no storage needed", __func__);
	}

	ESP_LOGI(TAG, "%s: done.", __func__);

	return ESP_OK;

}
