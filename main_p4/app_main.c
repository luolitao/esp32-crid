/* ================================================================
 * ESP32-P4 显示端（Host）
 *
 * 用途：在「P4 + C6」双芯片板（如微雪 ESP32-P4-WIFI6 系列）上，
 *       C6 跑扫描固件（main_rx，target=esp32c6）负责嗅探，
 *       P4 通过 UART 读取 C6 输出的 JSON 行，做显示/记录。
 *
 * 为什么这么拆：P4 自身没有射频，Wi-Fi 由板载 C6 经 SDIO 提供，
 *      而 esp_hosted 不实现 promiscuous 模式，原始 802.11 帧上不来，
 *      所以嗅探只能在 C6 本体上跑。
 *
 * 接线（默认值，可在 menuconfig/宏里改）：
 *   C6 U0TXD (GPIO16) ──> P4 GPIO21 (UART1 RX)
 *   C6 U0RXD (GPIO17) <── P4 GPIO22 (UART1 TX)
 *   GND ──────────────── GND
 * ================================================================ */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "cJSON.h"

#define HOST_UART_PORT      UART_NUM_1
#define HOST_UART_RX_PIN    21
#define HOST_UART_TX_PIN    22
#define HOST_UART_BAUD      115200
#define HOST_UART_RX_BUF    2048

#define LINE_MAX_LEN        768
#define MAX_TRACKED         16
#define UPDATE_PRINT_MS     1000    /* 同一架飞机最多每秒打印一条位置更新 */
#define STATS_PERIOD_MS     10000

static const char *TAG = "P4_HOST";

typedef struct {
    char     mac[18];
    char     uas_id[32];
    char     category[24];
    int      rssi;
    uint32_t count;
    uint32_t last_seen_ms;
    uint32_t last_print_ms;
    bool     used;
} tracked_uav_t;

static tracked_uav_t s_uavs[MAX_TRACKED];

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* ---------------- JSON 小工具 ---------------- */

static const char *json_str(const cJSON *obj, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(item) ? item->valuestring : NULL;
}

static double json_num(const cJSON *obj, const char *key, bool *ok)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(item)) {
        if (ok) *ok = true;
        return item->valuedouble;
    }
    if (ok) *ok = false;
    return 0.0;
}

/* ---------------- 追踪表 ---------------- */

static tracked_uav_t *find_uav(const char *mac)
{
    for (int i = 0; i < MAX_TRACKED; i++) {
        if (s_uavs[i].used && strcmp(s_uavs[i].mac, mac) == 0) {
            return &s_uavs[i];
        }
    }
    return NULL;
}

static tracked_uav_t *create_uav(const char *mac)
{
    for (int i = 0; i < MAX_TRACKED; i++) {
        if (!s_uavs[i].used) {
            memset(&s_uavs[i], 0, sizeof(s_uavs[i]));
            strncpy(s_uavs[i].mac, mac, sizeof(s_uavs[i].mac) - 1);
            s_uavs[i].used = true;
            return &s_uavs[i];
        }
    }
    /* 表满：回收最久未更新的那一架 */
    tracked_uav_t *oldest = &s_uavs[0];
    for (int i = 1; i < MAX_TRACKED; i++) {
        if (s_uavs[i].last_seen_ms < oldest->last_seen_ms) {
            oldest = &s_uavs[i];
        }
    }
    memset(oldest, 0, sizeof(*oldest));
    strncpy(oldest->mac, mac, sizeof(oldest->mac) - 1);
    oldest->used = true;
    return oldest;
}

static int active_uav_count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_TRACKED; i++) {
        if (s_uavs[i].used) n++;
    }
    return n;
}

/* ---------------- 事件处理 ---------------- */

static void handle_uav_event(const cJSON *root, const char *evt)
{
    const char *mac = json_str(root, "mac");
    if (mac == NULL) return;

    uint32_t t = now_ms();
    bool is_new = (find_uav(mac) == NULL);
    tracked_uav_t *uav = is_new ? create_uav(mac) : find_uav(mac);
    if (uav == NULL) return;

    uav->count++;
    uav->last_seen_ms = t;

    bool ok = false;
    double rssi = json_num(root, "rssi", &ok);
    if (ok) uav->rssi = (int)rssi;

    /* 识别码与分类：GB 46750 在 basic_id / gb46750 两处都可能带分类 */
    const cJSON *basic = cJSON_GetObjectItemCaseSensitive(root, "basic_id");
    const cJSON *gb = cJSON_GetObjectItemCaseSensitive(root, "gb46750");

    const char *uas_id = basic ? json_str(basic, "uas_id") : NULL;
    if (uas_id) {
        strncpy(uav->uas_id, uas_id, sizeof(uav->uas_id) - 1);
    }

    const char *cat = NULL;
    if (basic) cat = json_str(basic, "ua_category_name");
    if (cat == NULL && gb) cat = json_str(gb, "ua_category_name");
    if (cat) {
        strncpy(uav->category, cat, sizeof(uav->category) - 1);
    }

    const char *proto = json_str(root, "protocol");

    if (is_new) {
        printf("[%6.1fs] NEW  %s  rssi=%d  cat=%s  id=%s  (%s)\n",
               t / 1000.0, uav->mac, uav->rssi,
               uav->category[0] ? uav->category : "-",
               uav->uas_id[0] ? uav->uas_id : "-",
               proto ? proto : "-");
        fflush(stdout);
        uav->last_print_ms = t;
        return;
    }

    if (strcmp(evt, "uav_update") != 0) return;
    if (t - uav->last_print_ms < UPDATE_PRINT_MS) return;

    const cJSON *loc = cJSON_GetObjectItemCaseSensitive(root, "location");
    if (loc == NULL) return;

    bool has_lat = false, has_lon = false, has_alt = false, has_h = false;
    double lat = json_num(loc, "latitude", &has_lat);
    double lon = json_num(loc, "longitude", &has_lon);
    double alt = json_num(loc, "alt_geo", &has_alt);
    if (!has_alt) alt = json_num(loc, "alt_baro", &has_alt);
    double h = json_num(loc, "height", &has_h);
    const char *status = json_str(loc, "status");

    if (has_lat && has_lon) {
        printf("[%6.1fs] UPD  %s  %.6f, %.6f  alt=%s%.1fm  h=%s%.1fm  #%u  %s\n",
               t / 1000.0, uav->mac, lat, lon,
               has_alt ? "" : "?", alt,
               has_h ? "" : "?", h,
               (unsigned)uav->count,
               status ? status : "-");
    } else {
        printf("[%6.1fs] UPD  %s  (no location)  #%u\n",
               t / 1000.0, uav->mac, (unsigned)uav->count);
    }
    fflush(stdout);
    uav->last_print_ms = t;
}

static void handle_line(char *line, uint32_t *parsed, uint32_t *bad)
{
    while (*line == ' ' || *line == '\r') line++;
    if (*line != '{') return;   /* 启动期的横幅、日志残留一律忽略 */

    cJSON *root = cJSON_Parse(line);
    if (root == NULL) {
        (*bad)++;
        return;
    }
    (*parsed)++;

    const char *evt = json_str(root, "evt");
    if (evt != NULL) {
        if (strcmp(evt, "uav_discovery") == 0 || strcmp(evt, "uav_update") == 0) {
            handle_uav_event(root, evt);
        } else if (strcmp(evt, "uav_timeout") == 0) {
            const char *mac = json_str(root, "mac");
            tracked_uav_t *uav = mac ? find_uav(mac) : NULL;
            if (uav) {
                printf("[%6.1fs] GONE %s\n", now_ms() / 1000.0, uav->mac);
                fflush(stdout);
                uav->used = false;
            }
        }
    }
    cJSON_Delete(root);
}

/* ---------------- 串口读取 ---------------- */

static void host_uart_init(void)
{
    const uart_config_t cfg = {
        .baud_rate  = HOST_UART_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(HOST_UART_PORT, HOST_UART_RX_BUF, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(HOST_UART_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(HOST_UART_PORT, HOST_UART_TX_PIN, HOST_UART_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

static void reader_task(void *arg)
{
    (void)arg;
    static char line[LINE_MAX_LEN];
    size_t len = 0;
    uint32_t parsed = 0, bad = 0, dropped = 0;
    uint32_t last_stats = now_ms();

    uint8_t buf[256];

    while (1) {
        int n = uart_read_bytes(HOST_UART_PORT, buf, sizeof(buf), pdMS_TO_TICKS(200));
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n') {
                line[len] = '\0';
                handle_line(line, &parsed, &bad);
                len = 0;
            } else if (len < sizeof(line) - 1) {
                line[len++] = c;
            } else {
                len = 0;      /* 超长行：丢弃并重新同步 */
                dropped++;
            }
        }

        uint32_t t = now_ms();
        if (t - last_stats >= STATS_PERIOD_MS) {
            last_stats = t;
            int active = active_uav_count();
            printf("[%6.1fs] STAT  active=%d  parsed=%u  bad=%u  oversize=%u\n",
                   t / 1000.0, active, (unsigned)parsed, (unsigned)bad, (unsigned)dropped);
            for (int i = 0; i < MAX_TRACKED; i++) {
                if (!s_uavs[i].used) continue;
                printf("             - %s  %s  %s  rssi=%d  frames=%u  age=%.1fs\n",
                       s_uavs[i].mac,
                       s_uavs[i].category[0] ? s_uavs[i].category : "-",
                       s_uavs[i].uas_id[0] ? s_uavs[i].uas_id : "-",
                       s_uavs[i].rssi, (unsigned)s_uavs[i].count,
                       (t - s_uavs[i].last_seen_ms) / 1000.0);
            }
            fflush(stdout);
        }
    }
}

void app_main(void)
{
    printf("\n============================================\n");
    printf(" CRID Host (ESP32-P4) - 接收 C6 扫描端的 JSON\n");
    printf(" UART%d  RX=GPIO%d  TX=GPIO%d  %d bps\n",
           HOST_UART_PORT, HOST_UART_RX_PIN, HOST_UART_TX_PIN, HOST_UART_BAUD);
    printf("============================================\n");
    fflush(stdout);

    host_uart_init();
    xTaskCreate(reader_task, "crid_host_reader", 8192, NULL, 5, NULL);

    ESP_LOGI(TAG, "host bridge started");
}