# tools 目录说明

上位机侧用的辅助脚本，全部是 Python，跑在电脑上通过串口或 USB 与设备通信。

| 脚本 | 用途 |
| --- | --- |
| `esp32monitor.py` | 串口 JSON 监视器（TUI）。实时呈现设备输出的 JSON 流，按事件分类展示，退出时给会话摘要。 |
| `ota_util.py` | OTA 辅助工具。计算固件 MD5、生成带校验值的 C 头文件。 |
| `ridscanner-usb.py` | 走 USB 接口读取 RID 扫描结果。 |
| `china_crid_receiver_fixed.py` | 国标（GB 46750 / GB 42590）报文的接收与解析参考实现。 |

## 安装依赖

```bash
# 推荐用 uv（仓库已带 pyproject.toml / uv.lock）
uv sync

# 或者只用 pip 装串口库
pip install pyserial
```

## 常用命令

```bash
# 监视器：自动找串口，默认只显示无人机动态数据
python3 tools/esp32monitor.py

# 指定串口 + 静态身份模式（同一 MAC 的 Basic ID 只在首次或变化时打印）
python3 tools/esp32monitor.py -p /dev/tty.usbserial-A5069RR4 -m static

# OTA：算固件 MD5
python3 tools/ota_util.py firmware.bin

# OTA：生成带校验值的 C 代码
python3 tools/ota_util.py firmware.bin -c firmware_md5.c
```

`esp32monitor.py` 的 `-m/--mode` 可选值：`data`（默认）、`debug`、`static`、`all`。