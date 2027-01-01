set(crid_srcs
    app_main.c
    crid_sniffer.c
    crid_parser_common.c
    crid_parser_gb46750.c
    crid_parser_astm.c
    crid_parser_gb42590.c
    crid_tracker.c
    crid_display.c
    crid_json.c
    crid_ota.c
    crid_web.c
    crid_wifi_ap.c
    crid_web_api.c
)

# crid_usb_net（USB NCM 网卡）依赖 TinyUSB，仅 ESP32-S2/S3/P4 等带 USB-OTG 的芯片可用；
# ESP32 / ESP32-C3 / ESP32-C6 等没有 USB-OTG，编译时自动排除。
if(IDF_TARGET STREQUAL "esp32s2" OR IDF_TARGET STREQUAL "esp32s3" OR IDF_TARGET STREQUAL "esp32p4")
    list(APPEND crid_srcs crid_usb_net.c)
    set(crid_priv_requires opendroneid esp_tinyusb)
else()
    set(crid_priv_requires opendroneid)
endif()

idf_component_register(SRCS ${crid_srcs}
                       INCLUDE_DIRS ""
                       PRIV_REQUIRES ${crid_priv_requires}
                       REQUIRES nvs_flash esp_wifi esp_netif esp_event log esp_driver_uart esp_http_server esp_hw_support esp_system app_update esp_timer spi_flash)