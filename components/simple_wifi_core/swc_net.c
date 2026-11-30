/*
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

static t_wifi_connection_data wm_data;

static TimerHandle_t timer4tasktimer_tick = NULL;

static EventGroupHandle_t s_wifi_event_group;

static QueueHandle_t wm_task_queue;
static QueueHandle_t wm_event_queue;

static SemaphoreHandle_t wifi_connection_data_mutex = NULL;

static cJSON *ap_array = NULL;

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

void get_wifi_connection_data(t_wifi_connection_data *data) {
	memset(data, 0, sizeof(t_wifi_connection_data));

	if ( lock_wifi_connection_data(1000)) {
		memcpy(data, &wm_data, sizeof(t_wifi_connection_data));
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
char* wifi_status2text(t_wifi_status sts) {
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

char* swc_task2text(wm_task_idx_t task) {
	switch(task) {
	//case wmt_none:        return "T_NONE";
	//case wmt_start_sta:   return "T_START_STA";
	//case wmt_stop_sta:    return "T_STOP_STA";
	case wmt_start_ap:    return "T_START_AP";
	case wmt_stop_ap:     return "T_STOP_AP";
	case wmt_connect:     return "T_CONNECT";
	case wmt_disconnect:  return "T_DISCONNECT";
//	case wmt_reconfigure: return "T_RECONFIGURE";
	case wmt_wifi_scan:   return "T_WIFI_SCAN";
	case wmt_max:         return "T_MAX";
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

char *swc_event2text(wm_event_t event) {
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

	case APEVT_SCAN_START:       return "E_SCAN_START";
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

/**
 * add task only if there's a free slot in the queue,
 * otherwise task will be dumped
 *
 * if  'task' is equals to the last stored task no new entry is queued
 *
 * return
 *   ESP_OK - task stored in queue
 *   ESP_FAIL - no free slot or xQueueSend failed
 * /
static esp_err_t wm_add_task_cap(wm_queue_message_t *msg, int max_capacity){

	ESP_LOGI(TAG, "%s: store task 0x%04x (%s), cap=%d", __func__, msg->code, swc_task2text(msg->code), max_capacity);

	if ( max_capacity > 0) {
		int n;
		if ( (n=uxQueueMessagesWaiting(wm_task_queue)) >= max_capacity) {
			ESP_LOGW(TAG, "%s: task not stored, n_msg:%d exceeded capacity:%d", __func__, n, max_capacity);
			return ESP_FAIL;
		}
	}

	if ( xTimerIsTimerActive(timer4tasktimer_tick) == pdFALSE ) {
		xTimerStart(timer4tasktimer_tick, 0);
		ESP_LOGI(TAG, "%s: task timer for ticks started", __func__);
	}

	BaseType_t rc = xQueueSend( wm_task_queue, msg,  pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));
	if ( rc != pdTRUE) {
		ESP_LOGW(TAG, "%s: xQueueSend task 0x%04x failed", __func__, msg->code);
	}
	return rc == pdTRUE ? ESP_OK : ESP_FAIL;
}

static esp_err_t wm_add_task(wm_queue_message_t *msg){
	return wm_add_task_cap(msg, -1);
}

// */


static int swc_get_cycle_for_task4start(wm_task_idx_t task ){

	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return -1;
	}

	switch(task) {
	case wmt_stop_ap: return 20; // some delay
	default: return 1; // start task immediately
	}
	return -1;
}

static int swc_get_cycle_for_task4check_run(wm_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return -1;
	}
	return 60;
}

static int swc_get_cycle_for_task4rearm(wm_task_idx_t task ){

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

static wm_task_data_t *swc_add_task(wm_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return NULL;
	}

	wm_task_data_t *t = &wm_data.tasks[task];

//	int old_cycles = t->cycle;
//	swc_task_status_t old_status = t->status;

	t->is_triggered = true;

	if (t->status == swcts_idle) {
		t->cycle = swc_get_cycle_for_task4start(task);
		t->status = swcts_triggered;

		ESP_LOGI(TAG, "%s: task %d(%s) activated, status:%s, cycles:%d"
				, __func__
				, task, swc_task2text(task)
				, swc_task_status2text(t->status)
				, t->cycle);

	} else {
		ESP_LOGI(TAG, "%s: task:%d(%s) is already activated, status:%s, cycles:%d"
				, __func__
				, task, swc_task2text(task)
				, swc_task_status2text(t->status)
				, t->cycle);
	}

	if ( xTimerIsTimerActive(timer4tasktimer_tick) == pdFALSE ) {
		xTimerStart(timer4tasktimer_tick, 0);
		ESP_LOGI(TAG, "%s: task timer for ticks started", __func__);
	}


	return t;
}

static wm_task_data_t *swc_stop_task(wm_task_idx_t task ){
	if ( task < 0 || task >= wmt_max) {
		ESP_LOGE(TAG, "%s: invalid task %d", __func__, task);
		return NULL;
	}

	wm_task_data_t *t = &wm_data.tasks[task];

	int old_cycles = t->cycle;
	swc_task_status_t old_status = t->status;

	t->cycle = swc_get_cycle_for_task4rearm(task);
	t->status = swcts_waitfor_rearm;

	ESP_LOGI(TAG, "%s: task:%d, status:%s->%s, cycles:%d->%d"
			, __func__, task
			, swc_task_status2text(old_status), swc_task_status2text(t->status)
			, old_cycles, t->cycle);

	return t;
}


static esp_err_t swc_add_event(wm_queue_message_t *msg){

	ESP_LOGI(TAG, "%s: store event %d(%s)", __func__, msg->code, swc_event2text(msg->code));

	BaseType_t rc = xQueueSend( wm_event_queue, msg, pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));
	if ( rc != pdTRUE) {
		ESP_LOGW(TAG, "%s: xQueueSend event %d failed", __func__, msg->code);
	}
	return rc == pdTRUE ? ESP_OK : ESP_FAIL;
}


/**
 * Timer callbacks
 */

static void swc_cb_tasktimer_tick( TimerHandle_t xTimer ){
	ESP_LOGI(TAG, "%s: tick!", __func__);

	xEventGroupSetBits(s_wifi_event_group, APEVT_TASKTIMER_TICK);
	//wm_add_event(APEVT_TASKTIMER_TICK, NULL);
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
	wm_event_t evt;
	wm_queue_message_t msg = {.code=0, .param.ptr=NULL};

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
			wm_data.scan_number = 0;
			if ( lock_wifi_connection_data(200)) {
				wm_data.scan_number = event->number;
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
			if ( lock_wifi_connection_data(200)) {
				// store some network info ...
				memcpy(&wm_data.sta_ip_info, &event->ip_info, sizeof(wm_data.sta_ip_info));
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
	if ( memcmp(wm_data.wifi_sta_config.sta.ssid, wm_data.sta_ssid, MAX_SSID_LEN) ||
			memcmp(wm_data.wifi_sta_config.sta.password, wm_data.sta_passwd, MAX_PASSPHRASE_LEN)
	) {
		// credentials changed
		memcpy(wm_data.wifi_sta_config.sta.ssid, wm_data.sta_ssid, sizeof(wm_data.wifi_sta_config.sta.ssid));

		if ( strlen(wm_data.sta_passwd) > 0) {
			wm_data.wifi_sta_config.sta.threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD;
			memcpy(wm_data.wifi_sta_config.sta.password, wm_data.sta_passwd, sizeof(wm_data.wifi_sta_config.sta.password));
		} else {
			wm_data.wifi_sta_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
			memset(wm_data.wifi_sta_config.sta.password, 0, sizeof(wm_data.wifi_sta_config.sta.password));
		}
		ESP_LOGI(TAG, "%s: new credentials copied", __func__);

		ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wm_data.wifi_sta_config) );

		ESP_LOGI(TAG, "%s: new credentials activated", __func__);

		wm_data.retry_num= 0;
	}

}

/**
 * process an event, generate tasks if necessary
 */
static void swc_process_event(wm_queue_message_t *msg) {

	wm_event_t evt = msg->code;
	//wm_queue_message_t newmsg={.code=0, .param.ptr = NULL};

	if ( !lock_wifi_connection_data(1000)) {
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

//		task = wmt_start_sta;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		wm_data.sta_if_status = s_wifi_sta_started;
		wm_data.retry_num = 0;

		if ( strlen(wm_data.sta_ssid)) {
			// new task: connect
//			newmsg.code = wmt_connect;
//			wm_add_task(&newmsg);
			swc_add_task(wmt_connect);

			ESP_LOGI(TAG, "%s: %s, try to connect with ap SSID:%s, STA status:%s"
					, __func__
					, evtname
					, wm_data.sta_ssid
					, wifi_status2text(wm_data.sta_if_status)
			);
		} else {
			ESP_LOGI(TAG, "%s: %s, no acces point configured, no connect, STA status:%s"
					, __func__
					, evtname
					, wifi_status2text(wm_data.sta_if_status)
			);
		}
		break;

	case APEVT_STA_STOPPED:
		// STA interface stopped

		wm_data.sta_if_status = s_wifi_sta_stopped;
		wm_data.retry_num = 0;
		// no task required

		ESP_LOGI(TAG, "%s: %s, STA status:%s"
				, __func__
				, evtname
				, wifi_status2text(wm_data.sta_if_status)
		);
		break;

	case APEVT_STA_CONNECTED:
		// happy path: connected to access point
//		task = wmt_connect;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		swc_stop_task(wmt_connect); // if there's no running task

		wm_data.sta_connect_status = s_wifi_sta_connected;
		wm_data.retry_num = 0;

		char *apinfo="";
		if ( wm_data.ap_if_status != s_wifi_ap_stopped) {
			// AP not stopped, stop it
//			newmsg.code=wmt_stop_ap;
//			wm_add_task(&newmsg);
			swc_add_task(wmt_stop_ap);
			apinfo=" stop AP,";
		}

		ESP_LOGI(TAG, "%s: %s, connected with ap SSID:%s,%s STA status:%s/%s, AP: status:%s"
				, __func__
				, evtname
				, wm_data.sta_ssid
				, apinfo
				, wifi_status2text(wm_data.sta_if_status)
				, wifi_status2text(wm_data.sta_connect_status)
				, wifi_status2text(wm_data.ap_if_status)
				//, swc_mode2text(wm_data.wm_mode)
		);
		break;

	case  APEVT_STA_DISCONNECTED:
		// connection lost
		// - connect failed
		// - accesspoint is gone,
		// - credentials changed
		// try reconnect if STA or APSTA is up

//		task = wmt_disconnect | wmt_connect; // handle both tasks
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		swc_stop_task(wmt_connect);

		int reason = -1;
		{
			wm_task_data_t *disc_task = swc_stop_task(wmt_disconnect);
			if (disc_task) {
				reason  = disc_task->content.ival;
			}
		}
		wm_data.sta_connect_status = s_wifi_sta_disconnected;
		memset(&wm_data.sta_ip_info, 0, sizeof(wm_data.sta_ip_info));

		// check credentials
		swc_check_sta_credentials();

		//int reason = msg->param.ival;
		wm_data.sta_disconnect_reason = reason;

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
				(!tryit_again || wm_data.retry_num >= MAX_WIFI_CONNECT_RETRY) &&
				wm_data.ap_if_status == s_wifi_ap_stopped
		) {

			wm_data.ap_if_status = s_wifi_ap_starting;

			// new task: start AP
//			newmsg.code= wmt_start_ap;
//			wm_add_task(&newmsg);
			swc_add_task(wmt_start_ap);

			ESP_LOGI(TAG, "%s: %s, after %d retries, activate AP mode *******"
					, __func__, evtname, wm_data.retry_num);
		}

		if (strlen(wm_data.sta_ssid)) {
			if ( tryit_again) {
				// if there's an STA ssid (always) try reconnect
				wm_data.retry_num++;
				// new task: (re)connect
//				newmsg.code= wmt_connect;
//				wm_add_task(&newmsg);
				swc_add_task(wmt_connect);

				ESP_LOGI(TAG, "%s: %s retries:%d, try reconnect", __func__, evtname, wm_data.retry_num);
			}
		} else {
			// no credentials, start AP mode
//			newmsg.code = wmt_start_ap;
//			wm_add_task(&newmsg);
			swc_add_task(wmt_start_ap);

		}
		break;

	// ********** AP events ******************

	case APEVT_AP_STARTED:
		// AP started (by task or by init)
//		task = wmt_start_ap;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		swc_stop_task(wmt_start_ap);

		wm_data.ap_if_status = s_wifi_ap_started;
		wm_data.ap_connection_count = 0;
		wm_data.retry_num = 0;

		break;

	case APEVT_AP_STOPPED:
//		task = wmt_stop_ap;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		swc_stop_task(wmt_stop_ap);

		wm_data.ap_if_status = s_wifi_ap_stopped;
		wm_data.ap_connection_count = 0;
		wm_data.scan_repeats = 0;
		wm_data.retry_num = 0;

		ESP_LOGI(TAG, "%s: %s, AP status:%s"
				,__func__
				, evtname
				, wifi_status2text(wm_data.ap_if_status)
		);
		break;

	case APEVT_AP_CONNECTED:
		// ap connect occurs without a task

		wm_data.ap_connection_count++;

		ESP_LOGI(TAG, "%s: %s, client connected to AP, connections:%d"
				,__func__
				, evtname
				, wm_data.ap_connection_count);
		break;

	case  APEVT_AP_DISCONNECTED:
		// AP disconnect occur without a task
		wm_data.ap_connection_count--;
		if (wm_data.ap_connection_count <=0) {
			wm_data.ap_connection_count = 0;
		}

		ESP_LOGI(TAG, "%s: %s, client disconnected from AP, connections:%d"
				,__func__
				, evtname
				, wm_data.ap_connection_count);
		break;

	// *********** WIFI scan events ***********************

	case APEVT_SCAN_START:
		// start wifi scan ( by CMD_SCAN_START or by cycle)

		if ( wm_data.scan_repeats <= 0) {
			// new task: start initial wifi scan
			wm_data.scan_repeats = MAX_WIFI_SCAN_REPEATS;

//			newmsg.code = wmt_wifi_scan;
//			wm_add_task_cap(&newmsg, DEFAULT_QUEUE_CAP);
			swc_add_task(wmt_wifi_scan);

			ESP_LOGI(TAG, "%s: %s, start wifi scan, %d repeats", __func__, evtname, wm_data.scan_repeats);

		} else {
			wm_data.scan_repeats = MAX_WIFI_SCAN_REPEATS;
			ESP_LOGI(TAG, "%s: %s, wifi scan already triggered, reset repeats to %d", __func__, evtname, wm_data.scan_repeats);

		}
		break;

	case APEVT_SCAN_FAILED:
//		task = wmt_wifi_scan;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;

		swc_stop_task(wmt_wifi_scan);

		ESP_LOGW(TAG, "%s: %s, start of wifi scan failed", __func__, evtname);

		wm_data.scan_repeats--;
		if ( wm_data.scan_repeats > 0 ) {
			// Start a new WiFi Scan
//			newmsg.code = wmt_wifi_scan;
//			wm_add_task_cap(&newmsg, DEFAULT_QUEUE_CAP);
			swc_add_task(wmt_wifi_scan);

			ESP_LOGI(TAG, "%s, %s, start wifi scan, repeats:%d", __func__, evtname, wm_data.scan_repeats);

		} else {
			ESP_LOGI(TAG, "%s: %s, no more wifi scan repeats", __func__, evtname);
		}
		break;

	case APEVT_SCAN_DONE:
//		task = wmt_wifi_scan;
//
//		if ( !(wm_data.active_tasks & task)) {
//			ESP_LOGW(TAG, "%s: %s, task 0x%04x not active", __func__, evtname, task);
//		}
//		wm_data.active_tasks &= ~task;
//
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

		wm_data.scan_repeats--;
		if ( wm_data.scan_repeats > 0 ) {
//			newmsg.code = wmt_wifi_scan;
//			wm_add_task_cap(&newmsg, DEFAULT_QUEUE_CAP);
			swc_add_task(wmt_wifi_scan);
			ESP_LOGI(TAG, "%s, %s, start wifi scan, repeats:%d", __func__, evtname, wm_data.scan_repeats);

		} else {
			ESP_LOGI(TAG, "%s: %s, no more wifi scan repeats", __func__, evtname);
		}
		break;

		// ******** CMD bits **********************************

	case APEVT_CMD_SCAN_START:
		// trigger a new WIFI scan
//		newmsg.code = APEVT_SCAN_START;
//		wm_add_event(&newmsg);
//		//wm_add_event(APEVT_SCAN_START, NULL);

		swc_add_task(wmt_wifi_scan);
		ESP_LOGI(TAG, "%s, %s, start wifi scan", __func__, evtname);
		break;

	case APEVT_CMD_RECONFIGURE:
		evtname = "CMD_RECONFIGURE";

		wm_data.retry_num = 0;
		wm_data.scan_repeats = 0;
		esp_wifi_scan_stop();

//		newmsg.code = wmt_disconnect;
//		newmsg.param.ival = WIFI_REASON_UNSPECIFIED;
//		wm_add_task(&newmsg);
		{
			wm_task_data_t *disc_task = swc_add_task(wmt_disconnect);
			if ( disc_task) {
				disc_task->content.ival = WIFI_REASON_UNSPECIFIED;
			} else {
				ESP_LOGE(TAG, "%s: couldn't add task %d", __func__, wmt_disconnect);
			}
		}
		ESP_LOGI(TAG, "%s: %s, reconfigure STA to ap SSID:%s, password:%s, status STA:%s, AP:%s"
				, __func__
				, evtname
				, wm_data.sta_ssid
				, wm_data.sta_passwd
				, wifi_status2text(wm_data.sta_if_status)
				, wifi_status2text(wm_data.ap_if_status)
		);
		break;

	case APEVT_CMD_AP_STOP:
		evtname="CMD_AP_STOP";
		// AP mode no longer required.

		if ( wm_data.ap_if_status == s_wifi_ap_started) {
			// new task: stop AP
//			newmsg.code = wmt_stop_ap;
//			wm_add_task(&newmsg);
			swc_add_task(wmt_stop_ap);
			ESP_LOGI(TAG, "%s: %s, stop AP"
					, __func__, evtname
			);
		} else {
			ESP_LOGI(TAG, "%s: CMD_AP_STOP, AP isn't started, status STA:%s, AP:%s"
					, __func__
					, wifi_status2text(wm_data.sta_if_status)
					, wifi_status2text(wm_data.ap_if_status)
			);
		}
		break;

	default:
		ESP_LOGE(TAG, "%s: unexpected event %d", __func__, evt);
	}

	unlock_wifi_connection_data();

}

static void swc_execute_task(wm_task_idx_t task) {

	if ( task < 0 || task >= wmt_max) {
		return; // out of range
	}

	wm_task_data_t *t = &wm_data.tasks[task];
	esp_err_t rc = ESP_OK;
	char *info="";

	char msginfo[64];
	snprintf(msginfo, sizeof(msginfo),"task:%d(%s)",task, swc_task2text(task));

	wm_queue_message_t newmsg={.code=0, .param.ptr = NULL};

	t->status = swcts_started;
	t->cycle = swc_get_cycle_for_task4check_run(task);

	switch(task){
	//			case wmt_none:
	//				active_task = wmt_none; // ignored
	//				break;

	//			case wmt_start_sta:
	//				active_task = wmt_none; // ignored
	//				break;

	case wmt_start_ap:
		if ( swc_set_new_wifi_mode(WIFI_MODE_APSTA) == WIFI_MODE_NULL) {
			// no change, task finished now
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
			//active_task = wmt_none;
		};
		break;
	case wmt_stop_ap:
		if ( swc_set_new_wifi_mode(WIFI_MODE_STA) == WIFI_MODE_NULL){
			// no change, task finished now
			//					active_task = wmt_none;
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
		break;

	case wmt_connect:
		// esp_wifi_connect also returns ‘ESP_OK’ if a connection already exists
		// but no event is made
//		if ( !lock_wifi_connection_data(1000)) {
//			ESP_LOGE(TAG, "%s: %s, lock_wifi_connection_data failed, couldn't process task", __func__,  msginfo);
//			return;
//		}
		if ( wm_data.sta_connect_status != s_wifi_sta_connected) {
			// init or disconnected
			rc = esp_wifi_connect();
		} else {
			info=", already connected";
			//active_task = wmt_none; // ignored
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
//		unlock_wifi_connection_data();
		break;

	case wmt_disconnect:
		// esp_wifi_disconnect also returns ‘ESP_OK’ if it is already disconnected
		// but no event is made
//		if ( !lock_wifi_connection_data(1000)) {
//			ESP_LOGE(TAG, "%s: %s, lock_wifi_connection_data failed, couldn't process task", __func__,  msginfo);
//			return;
//		}
		if ( wm_data.sta_connect_status == s_wifi_sta_connected) {
			info = ", disconnect";
			rc = esp_wifi_disconnect();
		} else {
			info=", already disconnected";
			newmsg.code = APEVT_STA_DISCONNECTED;
			swc_add_event(&newmsg);

			//swc_check_sta_credentials();
			//active_task = wmt_none; // ignored
			t->status = swcts_waitfor_rearm;
			t->cycle = swc_get_cycle_for_task4rearm(task);
		}
//		unlock_wifi_connection_data();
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

		// store the new task
//		if ( !lock_wifi_connection_data(1000)) {
//			ESP_LOGE(TAG, "%s: NEW TASK, task, %s, lock_wifi_connection_data failed, couldn't change task status"
//					, __func__,  msginfo);
//			return;
//		}
//		wm_data.active_tasks |= active_task;
//		wm_data.task_creation_usecs = esp_timer_get_time();
//		unlock_wifi_connection_data();

	} else {
		// ignored
		ESP_LOGI(TAG, "%s: NEW TASK, ignored%s, %s"
				, __func__
				, info
				, msginfo
		);
	}
	//		} else {
	//			xTimerStop( timer4tasktimer_tick, (TickType_t) 0 );
	//			ESP_LOGI(TAG, "%s: ups!, no messages in queue, task timer stopped", __func__);
	//		}

}

/**
 * process tasks starting with a event bit trigger
 *
 * if there are active tasks, do not read the queue
 * Once a message has been read from the queue, check whether it is a duplicate
 */
static void swc_process_tasks() {

	//wm_queue_message_t newmsg={.code=0, .param.ptr = NULL};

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

	if ( !lock_wifi_connection_data(1000)) {
		ESP_LOGE(TAG, "%s: lock_wifi_connection_data failed, couldn't process task:%d(%s)", __func__, bits, swc_task2text(bits));
		return;
	}

	int active_tasks=0;

	for ( wm_task_idx_t task=0; task < wmt_max; task++) {
		wm_task_data_t *t=&wm_data.tasks[task];
		int d_active=1;

		switch (t->status) {
		case swcts_idle: // nothing to do
			d_active = 0;
			break;

		case swcts_triggered:
			if ( t->cycle == 0) {
				// Start task TODO
				swc_execute_task(task);
				ESP_LOGI(TAG, "%s: task:%s, started, status:%s, cycles:%d"
						, __func__
						, swc_task2text(task)
						, swc_task_status2text(t->status)
						, t->cycle
				);
			} else {
				(t->cycle)--;
			}
			break;

		case swcts_started:
			if ( t->cycle == 0) {
				// not completed within a reasonable time
				ESP_LOGW(TAG, "%s: task:%s, status:%s, not completed within a reasonable time, canceled"
						,__func__
						, swc_task2text(task)
						, swc_task_status2text(t->status)
						);
				t->cycle = swc_get_cycle_for_task4rearm(task);
				t->status = t->cycle == 0 ? swcts_idle: swcts_waitfor_rearm;
			} else {
				(t->cycle)--;
			}
			break;

		case swcts_waitfor_rearm:
			if ( t->cycle == 0) {
				if ( t->is_triggered) {
					t->is_triggered = false;
					// restart task TODO
					swc_execute_task(task);

					ESP_LOGI(TAG, "%s: task:%s, restarted, status:%s, cycles:%d"
							, __func__
							, swc_task2text(task)
							, swc_task_status2text(t->status)
							, t->cycle
					);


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
		active_tasks += d_active;
	}

	if ( active_tasks==0) {
		// Stop timer
		xTimerStop( timer4tasktimer_tick, (TickType_t) 0 );
		ESP_LOGI(TAG, "%s: no active tasks, task timer stopped", __func__);
	}

	unlock_wifi_connection_data();

/*
	if ( wm_data.active_tasks) {
		char txt[128];
		memset(txt, 0, sizeof(txt));
		int bit=1;
		for ( int i=0; i<16; i++) {
			if ( wm_data.active_tasks & bit) {
				//ESP_LOGI(TAG, "%s: active task:%s", __func__, wm_task2text(bit));
				strlcat(txt, " ", sizeof(txt));
				strlcat(txt, swc_task2text(bit), sizeof(txt));
			}
			bit <<=1;
		}

		int64_t diff = esp_timer_get_time() - wm_data.task_creation_usecs;
		if ( diff < MAX_TASK_EXEC_USECS) {
			ESP_LOGI(TAG, "%s: active tasks, no queue reading, 0x%04x (%s)", __func__, wm_data.active_tasks, txt);
			unlock_wifi_connection_data();
			return;
		} else {
			ESP_LOGW(TAG, "%s: active tasks, 0x%04x (%s), canceled", __func__, wm_data.active_tasks, txt);
			wm_data.active_tasks = 0;
		}
	}
	unlock_wifi_connection_data();

	if ( uxQueueMessagesWaiting(wm_task_queue) > 0 ) {
		// there is something in the queue
		// try to get a single task from the queue (no loop needed)
		wm_queue_message_t msg;
		BaseType_t rcq = xQueueReceive( wm_task_queue, &msg, pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));


		esp_err_t rc=ESP_OK;
		char *info="";

		if( rcq == pdTRUE ) {
			wm_task_t active_task = msg.code;
			char msginfo[64];
			snprintf(msginfo, sizeof(msginfo),"task:%d(%s)",msg.code, swc_task2text(msg.code));

			// if the next pending message has the same code, dump it
			wm_queue_message_t nxt_msg;
			int n_duplicates=0;
			while (xQueuePeek( wm_task_queue, &nxt_msg, ( TickType_t ) 10 ) ) {
				if (nxt_msg.code == msg.code) {
					xQueueReceive( wm_task_queue, &nxt_msg, ( TickType_t ) 10 );
					n_duplicates++;
				} else {
					break;
				}
			}
			if ( n_duplicates>0) {
				ESP_LOGI(TAG,"%s: %s, %d duplicates", __func__, msginfo, n_duplicates);
			}

			switch(msg.code){
			case wmt_none:
				active_task = wmt_none; // ignored
				break;

//			case wmt_start_sta:
//				active_task = wmt_none; // ignored
//				break;

			case wmt_start_ap:
				if ( swc_set_new_wifi_mode(WIFI_MODE_APSTA) == WIFI_MODE_NULL) {
					// no change, no active task
					active_task = wmt_none;
				};
				break;
			case wmt_stop_ap:
				if ( swc_set_new_wifi_mode(WIFI_MODE_STA) == WIFI_MODE_NULL){
					// no change, no active task
					active_task = wmt_none;
				}
				break;

			case wmt_connect:
				// esp_wifi_connect also returns ‘ESP_OK’ if a connection already exists
				// but no event is made
				if ( !lock_wifi_connection_data(1000)) {
					ESP_LOGE(TAG, "%s: %s, lock_wifi_connection_data failed, couldn't process task", __func__,  msginfo);
					return;
				}
				if ( wm_data.sta_connect_status != s_wifi_sta_connected) {
					// init or disconnected
					rc = esp_wifi_connect();
				} else {
					info=", already connecting";
					active_task = wmt_none; // ignored
				}
				unlock_wifi_connection_data();
				break;

			case wmt_disconnect:
				// esp_wifi_disconnect also returns ‘ESP_OK’ if it is already disconnected
				// but no event is made
				if ( !lock_wifi_connection_data(1000)) {
					ESP_LOGE(TAG, "%s: %s, lock_wifi_connection_data failed, couldn't process task", __func__,  msginfo);
					return;
				}
				if ( wm_data.sta_connect_status == s_wifi_sta_connected) {
					info = ", disconnect";
					rc = esp_wifi_disconnect();
				} else {
					info=", already disconnected";
					newmsg.code = APEVT_STA_DISCONNECTED;
					wm_add_event(&newmsg);

					//swc_check_sta_credentials();
					active_task = wmt_none; // ignored
				}
				unlock_wifi_connection_data();
				break;

			case wmt_wifi_scan:
				rc = swc_start_wifi_scan();
				if ( rc != ESP_OK) {
					newmsg.code = APEVT_SCAN_FAILED;
					wm_add_event(&msg);
				}
				break;

			default:
				ESP_LOGE(TAG, "%s: TASK 0x%04x NYI", __func__, msg.code);
				active_task = wmt_none;
				rc = ESP_FAIL;
			}

			// some logging
			if ( active_task) {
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

				// store the new task
				if ( !lock_wifi_connection_data(1000)) {
					ESP_LOGE(TAG, "%s: NEW TASK, task, %s, lock_wifi_connection_data failed, couldn't change task status", __func__,  active_task, swc_task2text(active_task));
					return;
				}
				wm_data.active_tasks |= active_task;
				wm_data.task_creation_usecs = esp_timer_get_time();
				unlock_wifi_connection_data();

			} else {
				// ignored
				ESP_LOGI(TAG, "%s: NEW TASK, ignored%s, %s"
						, __func__
						, info
						, msginfo
				);
			}
		} else {
			xTimerStop( timer4tasktimer_tick, (TickType_t) 0 );
			ESP_LOGI(TAG, "%s: ups!, no messages in queue, task timer stopped", __func__);
		}

	} else {
		// stop the timer
		xTimerStop( timer4tasktimer_tick, (TickType_t) 0 );
		ESP_LOGI(TAG, "%s: no active tasks, no messages in queue, task timer stopped", __func__);
	}
 // */
}

/************************************
 *
 * main task for networking
 *
 ***********************************/
static void swc_main_task(void* arg) {
	ESP_LOGI(TAG, "%s: start", __func__);


	// reset tasks
	//wm_data.active_tasks = wmt_none;
	memset(&wm_data.tasks, 0, sizeof(wm_data.tasks));

	// **** Initialize interfaces ****

	wm_data.esp_netif_sta = esp_netif_create_default_wifi_sta();

	// set hostname before interface comes up
	if ( strlen(wm_data.hostname))
		ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_hostname(wm_data.esp_netif_sta, wm_data.hostname));

	wm_data.esp_netif_ap = esp_netif_create_default_wifi_ap();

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
	wm_data.wifi_ap_config.ap.channel = ESP_AP_WIFI_CHANNEL;
	wm_data.wifi_ap_config.ap.max_connection = MAX_STA_CONN;
	wm_data.wifi_ap_config.ap.pmf_cfg.required = false;

	// set AP SSID
	memcpy(wm_data.wifi_ap_config.ap.ssid, wm_data.ap_ssid, sizeof(wm_data.wifi_ap_config.ap.ssid));
	wm_data.wifi_ap_config.ap.ssid_len = strlen(wm_data.ap_ssid);

	// set AP connect credentials
	if ( strlen(wm_data.ap_passwd) < WPA2_MINIMUM_PASSWORD_LENGTH ){
		wm_data.wifi_ap_config.ap.authmode = WIFI_AUTH_OPEN;
		memset( wm_data.wifi_ap_config.ap.password, 0, sizeof(wm_data.wifi_ap_config.ap.password) );

	} else {
		wm_data.wifi_ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
		memcpy(wm_data.wifi_ap_config.ap.password, wm_data.ap_passwd, sizeof(wm_data.wifi_ap_config.ap.password));
	}

	// DHCP AP configuration
	esp_netif_dhcps_stop(wm_data.esp_netif_ap); // DHCP client/server must be stopped before setting new IP information.
	esp_netif_ip_info_t ap_ip_info;
	memset(&ap_ip_info, 0, sizeof(ap_ip_info));
	inet_pton(AF_INET, DEFAULT_AP_IP, &ap_ip_info.ip);
	inet_pton(AF_INET, DEFAULT_AP_GATEWAY, &ap_ip_info.gw);
	inet_pton(AF_INET, DEFAULT_AP_NETMASK, &ap_ip_info.netmask);
	ESP_ERROR_CHECK(esp_netif_set_ip_info(wm_data.esp_netif_ap, &ap_ip_info));
	ESP_ERROR_CHECK(esp_netif_dhcps_start(wm_data.esp_netif_ap));

	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wm_data.wifi_ap_config));
	//TODO ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, wifi_settings.ap_bandwidth));
	//TODO ESP_ERROR_CHECK(esp_wifi_set_ps(wifi_settings.sta_power_save));

	ESP_LOGI(TAG, "%s: AP config finished. SSID:'%s' password:'%s' channel:%d",
			__func__
			, wm_data.ap_ssid
			, wm_data.ap_passwd
			, ESP_AP_WIFI_CHANNEL
	);


	// ****** Initialize STA ******************************************

	wm_data.wifi_sta_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
	wm_data.wifi_sta_config.sta.failure_retry_cnt = MAX_WIFI_CONNECT_RETRY;
	// Authmode threshold resets to WPA2 as default if auth mode threshold equals WIFI_AUTH_OPEN
	// and password matches WPA2 standards (password len => 8).
	// If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
	// to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
	// WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
	wm_data.wifi_sta_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;


	memcpy(wm_data.wifi_sta_config.sta.ssid, wm_data.sta_ssid, sizeof(wm_data.wifi_sta_config.sta.ssid));

	if ( strlen(wm_data.sta_passwd) >= 8) {
		wm_data.wifi_sta_config.sta.threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD;
		memcpy(wm_data.wifi_sta_config.sta.password, wm_data.sta_passwd, sizeof(wm_data.wifi_sta_config.sta.password));
	} else {
		wm_data.wifi_sta_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
		memset(wm_data.wifi_sta_config.sta.password, 0, sizeof(wm_data.wifi_sta_config.sta.password));

	}

	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wm_data.wifi_sta_config) );

	// decide processing mode
	//wm_data.wifi_mode = WIFI_MODE_NULL;
	wifi_mode_t wifi_mode = WIFI_MODE_NULL;

	if (strlen(wm_data.sta_ssid)) {
		// with configured SSID start STA interface only,
		// it's not necessary to bring the AP up for now
		// try to connect

		//wm_data.
		wifi_mode = WIFI_MODE_STA;

		wm_data.ap_if_status = s_wifi_ap_stopped;
		wm_data.sta_if_status = s_wifi_sta_starting;
		//wm_data.wm_mode = wmm_sta;

		// to early XXX
		// wm_add_task(wmt_start_sta, NULL);
	} else {
		// without a configured SSID we need the AP interface on start (STA is needed for WIFI scan)
		// but mode is AP only
		//wm_data.
		wifi_mode = WIFI_MODE_APSTA;
		wm_data.ap_if_status = s_wifi_ap_starting;
		wm_data.sta_if_status = s_wifi_sta_not_configured;
		//wm_data.wm_mode = wmm_ap;

		//wm_add_task(wmt_start_sta, NULL);
		//wm_add_task(wmt_start_ap, NULL);
	}

	ESP_LOGI(TAG, "%s: STA config finished. SSID:'%s' password:'%s'"
			, __func__
			, wm_data.wifi_sta_config.sta.ssid
			, wm_data.wifi_sta_config.sta.password
	);

	// ***** Start WiFi ***************************************
	ESP_LOGI(TAG,"%s: start wifi with mode %s, status AP:%s, STA:%s"
			, __func__
			//, (wm_data.wifi_mode==WIFI_MODE_STA ? "STA" : WIFI_MODE_APSTA ? "APSTA" : "???")
			, (wifi_mode==WIFI_MODE_STA ? "STA" : WIFI_MODE_APSTA ? "APSTA" : "???")
			, wifi_status2text(wm_data.ap_if_status)
			, wifi_status2text(wm_data.sta_if_status)

	);
	//ESP_ERROR_CHECK(esp_wifi_set_mode(wm_data.wifi_mode));
	ESP_ERROR_CHECK(esp_wifi_set_mode(wifi_mode));

	ESP_ERROR_CHECK(esp_wifi_start());

	// *****************  start network service main loop ****************************

	wm_queue_message_t evt;

	while(1) {

		// wait for event
		BaseType_t rcq = xQueueReceive( wm_event_queue, &evt, pdMS_TO_TICKS(QUEUE_TIMEOUT_MILLIES));

		if( rcq == pdTRUE ) {
			// has event
			//EventBits_t bits = evt.code;
			//ESP_LOGI(TAG, "%s: PROCESSING EVENT 0x%04x", __func__, bits);
			swc_process_event(&evt);
		}

		swc_process_tasks();

	} // while
}

/**
 * TODO get it from storage
 */
esp_err_t init_wifi_connection_data(wm_config_t *config) {
	memset(&wm_data, 0, sizeof(wm_data));

	strlcpy(wm_data.ap_ssid, (config->ap_ssid? config->ap_ssid:"esp32"), sizeof(wm_data.ap_ssid));
	strlcpy(wm_data.ap_passwd,(config->ap_password ? config->ap_password : "esp32pass"), sizeof(wm_data.ap_passwd));
	wm_data.ap_channel = config->ap_channel;

	strlcpy(wm_data.url, HTTP_URL_WIFI_MANAGER_ROOT, sizeof(wm_data.url));
	strlcat(wm_data.url, (config->url ? config->url :"wm.html"), sizeof(wm_data.url));
	strlcpy(wm_data.jsonroot, HTTP_URL_WIFI_MANAGER_ROOT, sizeof(wm_data.jsonroot));
	strlcat(wm_data.jsonroot, (config->jsonroot ? config->jsonroot :"wm"), sizeof(wm_data.jsonroot));

	strlcpy(wm_data.hostname, (config->hostname? config->hostname: "donkey"), sizeof(wm_data.hostname));

	// TODO from storage!!
	//strlcpy(wm_data.sta_ssid, "XXXX", sizeof(wm_data.sta_ssid));
	//strlcpy(wm_data.sta_passwd, "YYYYYYYY", sizeof(wm_data.sta_passwd));

	ESP_LOGI(TAG, "%s: AP:%s/%s/%d, STA:%s/%s, hostname:%s, url:%s, jsonroot:%s"
			, __func__
			, wm_data.ap_ssid
			, wm_data.ap_passwd
			, wm_data.ap_channel
			, wm_data.sta_ssid
			, wm_data.sta_passwd
			, wm_data.hostname
			, wm_data.url
			, wm_data.jsonroot
	);
	return ESP_OK;
}

/**
 * Initialize Simple Wifi Core
 */
esp_err_t init_simple_wifi_core(wm_config_t *config) {
	esp_err_t rc = ESP_OK;
	ESP_LOGI(TAG, "%s: start, ", __func__);

	// create system resources first before creating main task
	timer4tasktimer_tick = xTimerCreate(
			NULL,
			pdMS_TO_TICKS(TIMER4TASKTIMER_TICK_TIME),
			pdTRUE,
			( void * ) 0,
			swc_cb_tasktimer_tick);

	wifi_connection_data_mutex = xSemaphoreCreateMutex();
    s_wifi_event_group = xEventGroupCreate();
	wm_task_queue = xQueueCreate( DEFAULT_QUEUE_SIZE, sizeof( wm_queue_message_t) );
	wm_event_queue = xQueueCreate( DEFAULT_QUEUE_SIZE, sizeof( wm_queue_message_t) );

    // **** Init configuration ****
	rc = init_wifi_connection_data(config);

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
	ESP_LOGI(TAG, "%s: ssid:%s password:%s", __func__, (ssid?ssid:""), (password?password:""));

	if ( lock_wifi_connection_data(200)) {

		strlcpy(wm_data.sta_ssid, (ssid?ssid:""), sizeof(wm_data.sta_ssid));
		strlcpy(wm_data.sta_passwd, (password?password:""), sizeof(wm_data.sta_passwd));

		unlock_wifi_connection_data();
		//xEventGroupSetBits(s_wifi_event_group, APEVT_CMD_RECONFIGURE);
		//wm_add_event(APEVT_CMD_RECONFIGURE, NULL);
		wm_queue_message_t msg={.code=APEVT_CMD_RECONFIGURE, .param.ptr=NULL};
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
	wm_queue_message_t msg={.code=APEVT_CMD_SCAN_START, .param.ptr=NULL};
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
		wm_queue_message_t msg={.code=APEVT_CMD_AP_STOP, .param.ptr=NULL};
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

	t_wifi_connection_data wifi_connection_data;
	get_wifi_connection_data(&wifi_connection_data);

	// STA
	cJSON_AddStringToObject(jsta, "ssid", (const char*)wifi_connection_data.sta_ssid);
	//cJSON_AddStringToObject(jsta, "pw", (const char*)wifi_connection_data.sta_passwd);

	cJSON_AddStringToObject(jsta, "if_status", (const char*)wifi_status2text(wifi_connection_data.sta_if_status));
	cJSON_AddStringToObject(jsta, "conn_status", (const char*)wifi_status2text(wifi_connection_data.sta_connect_status));
	cJSON_AddNumberToObject(jsta, "disconnect_reason", wifi_connection_data.sta_disconnect_reason);

	char txt[32];
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&wifi_connection_data.sta_ip_info.ip));
	cJSON_AddStringToObject(jsta, "ip", (const char*)txt);
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&wifi_connection_data.sta_ip_info.netmask));
	cJSON_AddStringToObject(jsta, "netmask", (const char*)txt);
	snprintf(txt, sizeof(txt),IPSTR, IP2STR(&wifi_connection_data.sta_ip_info.gw));
	cJSON_AddStringToObject(jsta, "gw", (const char*)txt);

	// AP
	cJSON *jap = cJSON_CreateObject();
	cJSON_AddItemToObject(jmain, "ap", jap);

	cJSON_AddStringToObject(jap, "ssid", (const char*)wifi_connection_data.ap_ssid);
	//cJSON_AddStringToObject(jap, "pw", (const char*)wifi_connection_data.ap_passwd);
	cJSON_AddStringToObject(jap, "status", (const char*)wifi_status2text(wifi_connection_data.ap_if_status));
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


	strlcpy(txt, "OK", sizeof(txt));

	// optional Scan Wifi Result as 'aplist'
	if ( include_ap_list) {
		swc_trigger_start_wifi_scan();

		if(lock_wifi_connection_data(200)){

			cJSON *ap_array = swc_get_ap_list_json();
			cJSON_AddItemReferenceToObject(jmain, "aplist", ap_array);

			unlock_wifi_connection_data();

		} else {
			strlcpy(txt, "Internal Error", sizeof(txt));
		}
//	} else {
//		trigger_stop_wifi_scan();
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
		httpd_resp_send_chunk(req, wm_data.jsonroot, strlen(wm_data.jsonroot));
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


	if(strstr(req->uri, wm_data.jsonroot) == req->uri) {
		ESP_LOGI(TAG,"%s: jsonroot '%s' detected", __func__, wm_data.jsonroot);

		// xx_ap.json, xx_status.json or xx_store.html, with xx_ : jsonroot
		char *urls[]={HTTP_URL_WIFI_MANAGER_AP, HTTP_URL_WIFI_MANAGER_STATUS, HTTP_URL_WIFI_MANAGER_STORE, NULL };
		int i=0;
		for (i=0; urls[i]; i++) {
			char url[LEN_WIFI_MANAGER_URL];
			strlcpy(url, wm_data.jsonroot, sizeof(url));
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

	} else if ( strcmp(req->uri, wm_data.url) == 0) {
		// wifi manager main page
		ESP_LOGI(TAG,"%s: simple wifi core url '%s' detected", __func__, wm_data.url);
		swc_get_handler_wifi_html(req);

	} else {

		ESP_LOGI(TAG,"%s: url %s not for simple wifi core", __func__, req->uri);
		return false; // uri doesn't belong to the wifi manager
	}
	return true; // uri belongs to wifi manager and has been processed

}


