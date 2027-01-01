

# ESP32 C-RID (Remote ID Scanner & Simulator)

基于 ESP-IDF 6.0.1 开发的开源无人机远程识别（Remote ID, 简称 RID）工具系统。本项目集成了 RID 信号的扫描接收（Scanner）**与**模拟发射（Simulator）双重功能，完美兼容国际与国内主流行业标准，并提供结构化的 JSON 串口数据输出，极易整合至边缘计算网关、无人机地面站或低空安全监测系统。

主要部署在 **ESP32-S3** 芯片，同时向下兼容 **ESP32-C3** 等模组。

---

## 🚀 核心特性

* **双模一体化**：通过编译指令轻松切换“接收器（Scanner）”与“发射器（Simulator）”模式。
* **多标准全面兼容**：
* 国际标准：**ASTM F3411-22a** / **ASD-STAN prEN 4709-002**
* 中国国标：**GB 42590-2023** / **GB 46750-2025**


* **智能协议解析**：解析器通过检测消息头部特征（ASTM 为 `0xF1`，GB 42590 为 `0xF1`，GB 46750 为 `0xFF`）实现自动无缝识别。
* **工业级双端口设计**：
* **数据端口 (UART1 / GPIO17)**：纯净输出解析后的无人机数据（单行 JSON），方便下游设备（如树莓派、PC）直接解析。
* **调试端口 (USB CDC)**：输出系统启动、异常告警及详尽的解码失败诊断数据。


* **高可靠追踪引擎**：内置线程安全的无人机追踪表（Tracker），支持新机发现、持续活跃度监视，以及 5 分钟无信号自动超时清理。
* **完善的配套工具**：内置 Python 上位机，支持数据去重、分类过滤以及会话结束时的全局状态快照统计。

---

## 🛠️ 协议核心参数

项目遵循各大标准的无线电底层规范，默认核心参数如下：

| 参数 | 设定值 / 说明 |
| --- | --- |
| **OUI（组织唯一标识符）** | `FA:0B:BC` （ASTM / 中国国标统一使用） |
| **Vendor Type** | `0x0D` |
| **Wi-Fi 信道** | Channel 6（2.437 GHz） |
| **广播间隔** | 1 Hz （每秒广播 1 次） |
| **IE ID** | 221（Vendor Specific） |
| **消息格式** | Message Pack（含 Message Counter）、GB 46750-2025 格式 |

---

## 📂 项目结构

```text
├── main_rx/                      # 接收器（Scanner）：嗅探 + 解析 + Web/OTA
│   ├── app_main.c                # 主入口与任务编排
│   ├── crid_sniffer.c/h          # 混杂模式抓包，ISR 安全队列
│   ├── crid_parser_*.c           # 解码：ASTM F3411 / GB 46750 / GB 42590
│   ├── crid_tracker.c/h          # 无人机追踪表（线程安全、超时清理）
│   ├── crid_json.c/h             # JSON 输出
│   ├── crid_display.c/h          # 串口精简输出
│   ├── crid_web*.c/h             # Web 界面与 REST API
│   ├── crid_ota*.c/h             # OTA 升级
│   ├── crid_usb_net.c/h          # USB NCM 网卡（仅 S2/S3/P4 参与编译）
│   └── crid_enum_names.h         # 枚举名映射（X-Macro）
├── main_tx/                      # 发射器（Simulator）
├── main_p4/                      # ESP32-P4 显示端：读 C6 送来的 JSON 流
├── components/opendroneid/       # OpenDroneID 官方解码库
├── partition_table/              # 分区表（默认 / C3-C6 共用 4MB 两套）
├── docs/                         # 详细文档，索引见 docs/README.md
├── tools/                        # 上位机脚本，说明见 tools/README.md
├── .github/workflows/            # CI：C3 / C6 / P4 / 旧通用流程（手动）
├── sdkconfig.defaults            # 通用配置
├── sdkconfig.defaults.esp32c3    # C3 专用配置
├── sdkconfig.defaults.esp32c6    # C6 专用配置
└── CMakeLists.txt                # 顶层构建，用 -DMAIN_DIR 选组件目录
```

---

## 📦 编译与烧录

先看这张表确认你要编哪个：

| 目标 | 组件目录 | 配置文件 | 典型用途 | CI 工作流 |
| --- | --- | --- | --- | --- |
| ESP32-S3 | `main_rx` | `sdkconfig.defaults` | 主力接收器（8MB 板） | `ESP32 Build and Release (legacy)`（手动） |
| ESP32-C3 | `main_rx` | `sdkconfig.defaults.esp32c3` | 4MB 精简接收器 | `Build ESP32-C3 Firmware` |
| ESP32-C6 | `main_rx` | `sdkconfig.defaults.esp32c6` | P4 板载 C6 做嗅探 | `Build ESP32-C6 Firmware`（手动） |
| ESP32-P4 | `main_p4` | — | 读 C6 的 JSON 数据流 | `Build ESP32-P4 Host Firmware`（手动） |
| 任意 | `main_tx` | — | 模拟发射端 | — |

下面各节默认本地已配好 **ESP-IDF v6.0.1** 环境。切换目标靠两个参数：`set-target` 选芯片，`-DMAIN_DIR` 选组件目录。

### 1. 编译为接收器 (Scanner)

```bash
idf.py set-target esp32s3 -DMAIN_DIR=main_rx
idf.py build
idf.py flash monitor

```

### 2. 编译为发射器 (Simulator)

```bash
idf.py set-target esp32s3 -DMAIN_DIR=main_tx
idf.py build
idf.py flash monitor

```

### 3. 编译为 ESP32-C3 接收器 (Scanner)

ESP32-C3 使用单独的默认配置与分区表（4MB Flash）：

```bash
# 首次编译前清掉旧 sdkconfig，让 C3 默认配置生效
rm -f sdkconfig
idf.py -DMAIN_DIR=main_rx -DSDKCONFIG_DEFAULTS="$PWD/sdkconfig.defaults.esp32c3" set-target esp32c3

idf.py build
idf.py -p <PORT> flash monitor
```

C3 版本的硬件与配置差异：

| 项目 | ESP32-S3（默认） | ESP32-C3 |
| --- | --- | --- |
| 数据口 TX | GPIO17 | **GPIO4**（RX 预留 GPIO5） |
| 调试/日志口 | USB CDC | **USB Serial/JTAG**（插 USB-C 即可） |
| Flash | 8MB | 4MB |
| 分区表 | `factory` 1MB | `ota_0` / `ota_1` 各 1792KB |
| USB NCM 网卡 | 支持（TinyUSB） | 不支持（C3 无 USB-OTG，已自动关闭） |
| Web 入口 | USB NCM 网卡 `192.168.7.1` | **设备自带热点** `C-RID-XXXX`（密码 `crid12345`）→ `http://192.168.4.1` |

> 也可以在 Actions 中手动运行 `Build ESP32-C3 Firmware` 工作流，直接下载合并好的固件（`crid-c3-full.bin`，烧录地址 `0x0`）。

### 4. 编译为 ESP32-C6 扫描端（适配 ESP32-P4 双芯片板）

微雪 ESP32-P4-WIFI6 系列这类「P4 + C6」板子，P4 自身没有射频，Wi-Fi 由板载 ESP32-C6 通过 SDIO 协处理器提供。但乐鑫的 `esp_hosted` 目前**不实现 promiscuous 模式**（`esp_wifi_set_promiscuous` 等 API 在 hosted 中被标为 unsupported，原始 802.11 帧无法上送到 P4），因此扫描功能必须跑在 C6 本体上，P4 只做显示与存储。

```bash
rm -f sdkconfig
idf.py -DMAIN_DIR=main_rx -DSDKCONFIG_DEFAULTS="$PWD/sdkconfig.defaults.esp32c6" set-target esp32c6
idf.py build
idf.py -p <PORT> flash monitor
```

C6 版本的差异：

| 项目 | ESP32-C3 | ESP32-C6（P4 板载） |
| --- | --- | --- |
| 数据口 | UART1，TX=GPIO4 / RX=GPIO5 | **UART0，TX=GPIO16 / RX=GPIO17**（板载只引出这一组，见 H7 焊盘） |
| 调试/日志口 | USB Serial/JTAG | **USB Serial/JTAG**（UART0 已让给数据口，模块上通常未引出 USB，属正常） |
| Flash / 分区表 | 4MB / `partition_c3_4MB.csv` | 同上 |
| 与 P4 连接 | — | C6 的 U0TXD / U0RXD 接到 P4 的空闲 UART（40PIN 排针上取，如 GPIO22/GPIO21） |

> 烧录板载 C6 需要用它自己的 UART（板上 H7 排针，U0TXD / U0RXD / IO9 + GND），用 USB-TTL 或 ESP-Prog 接上后 `idf.py -p <PORT> flash`。烧写会覆盖微雪的 esp_hosted slave 固件，P4 随之失去 Wi-Fi（仍可用网口）；需要恢复时重新烧回微雪提供的 C6 固件即可。
>
> 也可以在 Actions 中手动运行 `Build ESP32-C6 Firmware` 工作流，产物为 `crid-esp32c6-<ref>-full.bin`（烧录地址 `0x0`）。

### 5. 编译为 ESP32-P4 显示端（`main_p4`）

P4 侧只负责把 C6 送来的 JSON 行解析成可读日志（后续可接屏幕或 Web 页面）。默认接线：

| 信号 | C6 侧 | P4 侧 |
| --- | --- | --- |
| 数据方向 C6 → P4 | U0TXD（GPIO16，H7 焊盘） | **GPIO21**（UART1 RX） |
| 数据方向 P4 → C6 | U0RXD（GPIO17，H7 焊盘） | **GPIO22**（UART1 TX） |
| 地 | GND | GND |

三个脚都能在板子 40PIN 排针或 H7 上直接取到，用杜邦线连即可，不需要动电烙铁。P4 的调试口（Type-C 走 CH343P，UART0 GPIO37/38）不受影响。

```bash
rm -f sdkconfig
idf.py -DMAIN_DIR=main_p4 set-target esp32p4
idf.py build
idf.py -p <PORT> flash monitor
```

串口输出示例：

```
[   0.0s] CRID Host (ESP32-P4) - 接收 C6 扫描端的 JSON
[  12.5s] NEW  AA:BB:CC:DD:EE:FF  rssi=-45  cat=light  id=1581F7FVC256J00D0EFS  (GB 46750)
[  13.6s] UPD  AA:BB:CC:DD:EE:FF  22.123456, 113.123456  alt=125.3m  h=100.0m  #12  airborne
[  22.5s] STAT  active=1  parsed=486  bad=0  oversize=0
             - AA:BB:CC:DD:EE:FF  light  1581F7FVC256J00D0EFS  rssi=-45  frames=486  age=0.2s
```

> 同一架飞机的位置更新最多每秒打印一条，避免刷屏；解析失败的坏行只计数不打印。

---

## 📊 数据输出与事件系统

系统产生的所有事件都会转换为标准的单行 JSON 对象进行分流输出。

### 端口映射表

* **数据端口（UART1 / GPIO17 TX @ 115200 baud）**：仅输出纯净的无人机业务数据。
* **调试端口（USB CDC / stdout）**：输出日志、错误、告警及诊断信息。*(注：数据端口内容默认也会镜像输出至 USB CDC 方便调试。)*

### 事件（`evt`）触发说明

| 事件类型 (`evt`) | 输出端口 | 触发时机与说明 |
| --- | --- | --- |
| `startup` | 调试端口 | 系统启动时，输出版本横幅与初始化核心参数。 |
| `status` | 数据端口 | 每 60 秒定期输出，报告当前抓包速率、活跃 UAV 计数等系统状态。 |
| `uav_discovery` | 数据端口 | 首次捕获到某全新 MAC 地址的无人机 RID 信号。 |
| `uav_update` | 数据端口 | 无人机信号解码成功后，高频输出其包含位置、速度、状态等完整字段的数据。 |
| `uav_status` | 数据端口 | 每 60 秒定期输出，包含各无人机当前的活跃时长（`age_ms`）。 |
| `uav_timeout` | 数据端口 | 某无人机连续 5 分钟未更新信号，将其从追踪表清除并发出该通知。 |
| `warning` / `error` | 调试端口 | 追踪表满、硬件初始化失败、任务创建异常等系统级告警。 |
| `decode_fail` | 调试端口 | 诊断专用。每累计失败 32 次输出一次，包含原始错误字节流供分析。 |

### `uav_update` 数据字段示例

```json
{
  "evt": "uav_update",
  "ts": 12345,
  "mac": "AA:BB:CC:DD:EE:FF",
  "rssi": -45,
  "channel": 6,
  "transport": "Wi-Fi Beacon",
  "protocol": "ASTM F3411",
  "msg_count": 10,
  "basic_id": {
    "id_type": "serial_number",
    "ua_type": "helicopter_or_multirotor",
    "uas_id": "SN12345678"
  },
  "location": {
    "status": "airborne",
    "latitude": 22.1234567,
    "longitude": 113.1234567,
    "alt_baro": 120.5,
    "alt_geo": 125.3,
    "height": 100.0,
    "height_ref": "over_takeoff",
    "direction": 45.0,
    "speed_h": 5.50,
    "speed_v": 0.00,
    "timestamp": 1234.5
  },
  "self_id": {
    "type": "text",
    "desc": "Drone #1"
  },
  "operator_id": {
    "type": 1,
    "id": "OP12345"
  }
}

```

> 💡 **提示**：未获取到的字段在 JSON 中将统一呈现为 `null`；所有枚举数据均采用规范的 `snake_case` 字符串呈现，对下游解析极度友好。

---

## 🖥️ 上位机监视器 (`tools/esp32monitor.py`)

位于 `tools/` 目录下的 Python 脚本可以实时捕获串口 JSON 流并分类呈现。

### 快速开始

```bash
# 安装依赖
pip install pyserial

# 自动检测串口，默认仅显示 UAV 核心动态数据
python3 tools/esp32monitor.py

# 指定物理串口并以“静态消息去重模式”运行（适合记录空中无人机注册身份）
python3 tools/esp32monitor.py -p /dev/tty.usbserial-A5069RR4 -m static

```

### 监视模式 (`-m` / `--mode`)

* `data`（默认）：仅关注无人机动态数据（`discovery`, `update`, `status`, `timeout`）。
* `debug`：仅监视系统运行日志、告警及解码失败诊断。
* `static`：**静态身份提取模式**。过滤位置等高频动态字段，每个 MAC 地址的静态信息（Basic ID, Self ID, Operator ID 等）仅在其首次出现或改变时输出一次，界面极度清爽。
* `all`：不加过滤器，打印硬件串口抛出的所有 JSON 原始事件。

> 💡 **会话摘要**：当你在终端按下 `Ctrl+C` 退出脚本时，监视器会自动输出一份详尽的图形化**会话摘要统计**（可通过 `--no-summary` 参数关闭）。摘要包含：系统运行时长、累计捕获设备总数、解码丢包率、以及每个活跃 MAC 地址最后留在空中的状态快照。

---

## 🌐 Web 状态页与 OTA 更新

RX 固件内置 HTTP 服务（端口 80）：可以在浏览器里查看设备状态、扫描统计、无人机追踪列表，也可以直接上传 `.bin` 做 OTA，不用连串口。

### 访问地址（按芯片区分）

| 芯片 | 网络入口 | 地址 |
| --- | --- | --- |
| ESP32-S3 / S2 / P4 | USB NCM 网卡（插上 USB 后系统多出一张网卡，DHCP 自动分配 IP） | `http://192.168.7.1` |
| ESP32 / ESP32-C3 / ESP32-C6 | 设备自带热点 SoftAP（无 USB-OTG，走不了 NCM） | 连 `C-RID-XXXX`，密码 `crid12345` → `http://192.168.4.1` |

- SSID 里的 `XXXX` 是 Wi-Fi MAC 末两字节，同场多台设备不会重名，串口日志里会打印完整 SSID 与 IP。
- 热点和扫描同时工作在信道 6（`FIXED_CHANNEL`）；设备自己发出的帧在嗅探回调里按本机 MAC 过滤，不会污染 beacon 统计。
- 热点最多允许 2 个客户端（手机 + 笔记本够用），省内存。
- 页面**没有登录认证**（早期文档写的 admin/esp32ota 认证并未实现），谁连上热点谁就能访问和 OTA，现场使用注意别把固件接口暴露给无关人员。

### 页面与接口

- `/`：状态页（芯片/Flash/堆/版本/运行时长 + OTA 上传表单）
- `/api/system/info`、`/api/system/status`、`/api/device/status`
- `/api/scan/stats`、`/api/uav/tracking`、`/api/network/status`、`/api/ota/progress`
- `POST /ota`：`multipart/form-data` 上传固件，写完后设备自动重启（`ota_0` / `ota_1` 交替）

### 排障要点

串口（C3 走 USB Serial/JTAG，115200）应该能看到这几行，缺哪一行就说明卡在哪一步：

```
I (xxx) C-RID AP: SoftAP "C-RID-3A5C" (pass crid12345) on channel 6, web: http://192.168.4.1
I (xxx) C-RID Web: Web server started on port 80 (free heap xxxxx bytes)
I (xxx) C-RID AP: station joined: xx:xx:xx:xx:xx:xx
```

- 没有 `SoftAP` 那行：芯片是 S2/S3/P4（本来就不开热点），或者 Wi-Fi 初始化失败。
- 没有 `Web server started` 那行：看紧跟着的错误码，`ESP_ERR_HTTPD_ALLOC_MEM` 表示堆不够（关掉别的任务或换更大堆的配置）。
- 有 `station joined` 但网页打不开：先确认手机没走「流量优先」，再试 `http://192.168.4.1/` 带斜杠访问。

---
## 📋 GB 46750-2025 协议支持

GB 46750-2025《民用无人驾驶航空器系统安全要求》是中国国家标准，专门针对民用无人机系统的远程识别功能制定了技术规范。本项目完全兼容该标准的数据格式解析。

### 协议特点

GB 46750-2025 协议格式如下：
- 格式：`[MessageCounter(1)] [0xFF data_type(1)] [版本号(1)] [数据内容长度(1)] [数据标识(3)] [数据内容(变长)]`
- 版本号：高3位 = 主版本(0x1)，低5位 = 子版本号
- 数据标识：固定3字节，用于标识数据内容类型
- 数据内容：变长数据，根据标识字节解析不同类型的无人机信息

### 支持的数据类型

| 标识字节 | 数据类型 | 说明 |
|---------|----------|------|
| 0x07 | 唯一标识符 | 20字节的无人机唯一ID |
| 0x06 | 实名登记号 | 8字节的实名登记号码 |
| 0x05 | 运行类别 | 0 未定义 / 1 开放类 / 2 特定类 / 3 审定类 |
| 0x04 | 无人机分类 | 按最大起飞重量划分：0 微型 / 1 轻型 / 2 小型 / 3 中型 / 4 大型 |
| 0x03 | RCS定位类型 | 无线电通信系统定位类型 |
| 0x02 | RCS位置 | 8字节经纬度坐标 (经度|纬度) |
| 0x0F | 无人机位置 | 8字节经纬度坐标 (经度|纬度) |
| 0x0E | 航向角 | 无人机当前航向角度 |
| 其他 | 更多数据项 | 支持扩展的无人机运行参数 |

> **注意**：GB 46750 没有 ASTM 那套 UA Type（固定翼 / 多旋翼 …），数据项 004 是「按重量划分的分类」。
> 因此 GB 46750 的 JSON 输出使用 `basic_id.ua_category` / `ua_category_name` / `ua_category_desc`，
> 不再输出会被误读的 `basic_id.ua_type`；具体机型号（如 Mavic 3）标准里不携带，只能靠唯一产品识别码外部匹配。

```json
"basic_id":{"id_type":"serial_number","uas_id":"1581F7FVC256J00D0EFS",
            "ua_category":1,"ua_category_name":"light","ua_category_desc":"轻型无人驾驶航空器"}
```

### 重要修正

在GB 46750-2025协议中，经纬度顺序为(经度|纬度)，而非传统(纬度|经度)顺序，项目代码中已正确处理此顺序差异。

---
