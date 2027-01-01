/**
 * crid_wifi_ap.c — 设备自带 Wi-Fi 热点（SoftAP）
 *
 * 设计说明：
 *   - 扫描端长期处于 promiscuous 模式并锁在 FIXED_CHANNEL 上，热点必须开在
 *     同一信道，否则一开热点就把扫描信道带跑。
 *   - 热点与 promiscuous 模式可以共存：自己发出的 Beacon/数据帧会被嗅探回调
 *     收到，用 crid_wifi_ap_is_own_mac() 过滤掉，避免污染 beacon 统计。
 *   - 只有 ESP32 / C3 / C6 这类没有 USB-OTG 的芯片才需要热点；S2/S3/P4 用
 *     USB NCM 网卡提供网络，保持原有行为不变。
 */

#include <stdio.h>
#include <string.h>

#include "sdkconfig.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_log.h"

#include "crid_json.h"
#include "crid_rx_types.h"
#include "crid_wifi_ap.h"

static const char *TAG = "C-RID AP";

#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32C3) || \
    defined(CONFIG_IDF_TARGET_ESP32C6)
#define CRID_AP_ENABLED 1
#else
#define CRID_AP_ENABLED 0
#endif

static bool    s_started = false;
static char    s_ssid[33] = {0};
static uint8_t s_mac[6]   = {0};

bool crid_wifi_ap_supported(void)
{
    return CRID_AP_ENABLED != 0;
}

const char *crid_wifi_ap_ssid(void)
{
    return (s_ssid[0] != '\0') ? s_ssid : "Not started";
}

bool crid_wifi_ap_is_own_mac(const unsigned char *mac)
{
    if (!s_started || mac == NULL) {
        return false;
    }
    return memcmp(mac, s_mac, sizeof(s_mac)) == 0;
}

#if CRID_AP_ENABLED

static void ap_event_handler(void *arg, esp_event_base_t base,
                             int32_t id, void *data)
{
    (void)arg;
    if (base != WIFI_EVENT) {
        return;
    }

    char msg[64];

    if (id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t *e = (wifi_event_ap_staconnected_t *)data;
        snprintf(msg, sizeof(msg), "station joined: " MACSTR, MAC2STR(e->mac));
        json_debug("RID_AP", msg);
        ESP_LOGI(TAG, "%s", msg);
    } else if (id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t *e = (wifi_event_ap_stadisconnected_t *)data;
        snprintf(msg, sizeof(msg), "station left: " MACSTR, MAC2STR(e->mac));
        json_debug("RID_AP", msg);
        ESP_LOGI(TAG, "%s", msg);
    }
}

esp_err_t crid_wifi_ap_prepare(void)
{
    char msg[96];

    /* 1. 创建 AP 网口：默认 IP 192.168.4.1，自带 DHCP Server */
    esp_netif_t *netif = esp_netif_create_default_wifi_ap();
    if (netif == NULL) {
        json_error("RID_AP", "failed to create default AP netif");
        return ESP_FAIL;
    }

    /* 2. SSID 用 MAC 末两字节区分同场的多台设备 */
    esp_read_mac(s_mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ssid, sizeof(s_ssid), "C-RID-%02X%02X", s_mac[4], s_mac[5]);

    /* 3. Wi-Fi 模式切到 AP */
    esp_err_t ret = esp_wifi_set_mode(WIFI_MODE_AP);
    if (ret != ESP_OK) {
        snprintf(msg, sizeof(msg), "set AP mode failed: %s", esp_err_to_name(ret));
        json_error("RID_AP", msg);
        return ret;
    }

    /* 4. 热点参数：与扫描信道一致，最多 2 个客户端即可（手机 + 笔记本） */
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    memcpy(cfg.ap.ssid, s_ssid, strlen(s_ssid));
    cfg.ap.ssid_len      = (uint8_t)strlen(s_ssid);
    memcpy(cfg.ap.password, CRID_AP_PASSWORD, strlen(CRID_AP_PASSWORD));
    cfg.ap.channel       = FIXED_CHANNEL;
    cfg.ap.max_connection= 2;
    cfg.ap.authmode      = WIFI_AUTH_WPA2_PSK;
    cfg.ap.pmf_cfg.required = false;

    ret = esp_wifi_set_config(WIFI_IF_AP, &cfg);
    if (ret != ESP_OK) {
        snprintf(msg, sizeof(msg), "set AP config failed: %s", esp_err_to_name(ret));
        json_error("RID_AP", msg);
        return ret;
    }

    /* 5. 客户端上下线日志，便于现场排查“连上了但打不开网页” */
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                        ap_event_handler, NULL, NULL);

    s_started = true;
    return ESP_OK;
}

void crid_wifi_ap_report(void)
{
    if (!s_started) {
        return;
    }

    esp_netif_ip_info_t ip_info;
    memset(&ip_info, 0, sizeof(ip_info));

    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (netif != NULL) {
        esp_netif_get_ip_info(netif, &ip_info);
    }

    char msg[128];
    snprintf(msg, sizeof(msg),
             "SoftAP \"%s\" (pass %s) on channel %d, web: http://" IPSTR,
             s_ssid, CRID_AP_PASSWORD, FIXED_CHANNEL, IP2STR(&ip_info.ip));

    json_debug("RID_AP", msg);
    ESP_LOGI(TAG, "%s", msg);
}

#else  /* !CRID_AP_ENABLED */

esp_err_t crid_wifi_ap_prepare(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

void crid_wifi_ap_report(void)
{
}

#endif /* CRID_AP_ENABLED */
