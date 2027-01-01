/**
 * crid_wifi_ap.h — 设备自带 Wi-Fi 热点（SoftAP）
 *
 * 没有 USB-OTG 网卡的芯片（ESP32 / ESP32-C3 / ESP32-C6）无法用 USB NCM 提供
 * 网络接口，Web 页面与 JSON API 只能走设备自己开的热点：
 *
 *   SSID     : C-RID-XXXX（取 MAC 末两字节）
 *   密码     : crid12345
 *   设备地址 : http://192.168.4.1（DHCP 给客户端分配 192.168.4.x）
 *   信道     : 与扫描信道一致（FIXED_CHANNEL）
 */

#ifndef CRID_WIFI_AP_H
#define CRID_WIFI_AP_H

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 热点密码（WPA2-PSK，至少 8 字符） */
#define CRID_AP_PASSWORD "crid12345"

/** 当前芯片是否支持自带热点（S2/S3/P4 走 USB NCM，不需要） */
bool crid_wifi_ap_supported(void);

/**
 * 配置并启用热点，必须在 esp_wifi_start() 之前调用。
 *
 * 内部依次完成：创建 WIFI_AP_DEF 网口（默认 192.168.4.1 + DHCP Server）、
 * 设置 Wi-Fi 模式为 AP、写入 SSID/密码/信道/最大连接数、注册 AP 事件日志。
 */
esp_err_t crid_wifi_ap_prepare(void);

/** esp_wifi_start() 之后调用：打印 SSID 与实际 IP，方便串口排查 */
void crid_wifi_ap_report(void);

/** 热点 SSID（未启用时返回 "Not started"） */
const char *crid_wifi_ap_ssid(void);

/** 该 MAC 是否属于本机热点（嗅探时用于过滤自己发出的帧） */
bool crid_wifi_ap_is_own_mac(const unsigned char *mac);

#ifdef __cplusplus
}
#endif

#endif // CRID_WIFI_AP_H
