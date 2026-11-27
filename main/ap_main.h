/*
 * ap_main.h
 *
 *  Created on: 06.11.2026
 *      Author: andreas
 */

#ifndef SOFTAP_STA_MAIN_AP_MAIN_H_
#define SOFTAP_STA_MAIN_AP_MAIN_H_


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



#endif /* SOFTAP_STA_MAIN_AP_MAIN_H_ */
