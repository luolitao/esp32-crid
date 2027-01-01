# C-RID 接收端 Web 状态页与 OTA 说明

> 本文档描述的是 **RX（接收端）固件当前实际实现的行为**。
> 早期版本里写过的「admin/esp32ota 基础认证」「MD5 校验」在代码中并未实现（`crid_ota_set_expected_md5()` 是空实现），本文已按现状修正。

## 1. 网络入口

HTTP 服务固定监听 80 端口，但「怎么连到设备」取决于芯片：

| 芯片 | 网络入口 | 浏览器地址 |
| --- | --- | --- |
| ESP32-S3 / ESP32-S2 / ESP32-P4 | USB NCM 虚拟网卡（`crid_usb_net.c`），插上 USB 后主机多出一张网卡，DHCP 分配 `192.168.7.x` | `http://192.168.7.1` |
| ESP32 / ESP32-C3 / ESP32-C6 | 设备自带热点 SoftAP（`crid_wifi_ap.c`），SSID `C-RID-XXXX`，密码 `crid12345`，DHCP 分配 `192.168.4.x` | `http://192.168.4.1` |

要点：

- 热点开在扫描信道（`FIXED_CHANNEL`，默认 6）上，和 promiscuous 嗅探共存；热点自己发出的 Beacon 在嗅探回调里按本机 MAC 过滤，不计入扫描统计。
- 热点最多 2 个客户端，节省内存。
- 页面与接口**没有认证**：连上热点/网卡的人都能访问和刷机。现场使用时不要把它当公网服务。

## 2. 页面与接口

| 路径 | 说明 |
| --- | --- |
| `GET /` | 状态页：芯片、Flash、堆、版本、运行时长，以及固件上传表单 |
| `GET /api/system/info` | 芯片型号/版本/Flash/堆 |
| `GET /api/system/status` | 系统 + OTA 汇总 |
| `GET /api/device/status` | 运行时长、Wi-Fi SSID/RSSI（AP 模式返回热点名）、堆 |
| `GET /api/scan/stats` | 扫描统计：总帧数、管理帧、RID 检出、队列溢出、beacon 数 |
| `GET /api/uav/tracking` | 当前追踪到的无人机列表 |
| `GET /api/network/status` | 当前网口的 IP / 网关 / 掩码（AP 模式取 `WIFI_AP_DEF`） |
| `GET /api/ota/progress` | OTA 状态与进度 |
| `POST /ota` | `multipart/form-data` 上传 `.bin`，字段名 `firmware` |

## 3. OTA 流程

1. 设备启动时 `crid_ota_web_init()` 起 HTTP 服务（堆不足只告警，不再直接失败）。
2. 浏览器把 `.bin` POST 到 `/ota`，固件写入 `ota_0` / `ota_1` 中当前未运行的那个分区。
3. 写完后 `esp_ota_set_boot_partition()` 切启动分区，2 秒后 `esp_restart()`。
4. 新固件若启动失败，可再用串口烧写 `full.bin` 回滚（`esptool.py ... write_flash 0x0 crid-*.bin`）。

分区表：`partition_table/partition_c3_4MB.csv`，`ota_0` / `ota_1` 各 1792KB，APP 超过这个大小就传不上去。

## 4. 排障

串口（C3 走 USB Serial/JTAG，115200）正常应出现：

```
I (xxx) C-RID AP: SoftAP "C-RID-3A5C" (pass crid12345) on channel 6, web: http://192.168.4.1
I (xxx) C-RID Web: Web server started on port 80 (free heap xxxxx bytes)
I (xxx) C-RID AP: station joined: xx:xx:xx:xx:xx:xx     ← 手机连上热点时
```

| 现象 | 排查 |
| --- | --- |
| 连不上热点 | 确认串口有 `SoftAP` 那行；没有就是 Wi-Fi 初始化失败，看上面的 error JSON |
| 抢到 IP 但 `192.168.4.1` 打不开 | 手机是否「移动数据优先」，先关蜂窝数据；地址带斜杠 `http://192.168.4.1/` 再试 |
| 网页能开但接口 500 | 堆不足：`GET /api/system/info` 看 `free_heap`，低于 20KB 时上传会失败 |
| 上传到 100% 但没重启 | 看是否 `esp_ota_end` 报 `ESP_ERR_OTA_VALIDATE_FAILED`（固件和芯片型号不匹配） |

## 5. 相关源码

| 文件 | 作用 |
| --- | --- |
| `main_rx/crid_wifi_ap.c` | SoftAP 热点（SSID/密码/信道/事件日志） |
| `main_rx/crid_web.c` | HTTP 服务启动、路由注册、根页面 |
| `main_rx/crid_web_api.c` | `/api/*` JSON 处理器 |
| `main_rx/crid_ota.c` | OTA 上传与分区切换 |
| `main_rx/crid_usb_net.c` | USB NCM 网卡（仅 S2/S3/P4 参与编译） |
