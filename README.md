# 网迹侦探 TraceLan

用 ESP32-S3 + W5500 做有线网络诊断，鸿蒙 App 通过 BLE 读取结果和操作探针。

- `firmware/` 是 ESP-IDF 固件，包含网络状态、DHCP、ARP、连通性诊断及按需热点。
- `app/` 是鸿蒙 ArkTS 界面，包含设备档案、诊断工具和报告导出。

## 构建

- 固件使用 ESP-IDF 5.5。在 `firmware/` 下运行 `idf.py set-target esp32s3` 和 `idf.py build`。
- 用 DevEco Studio 打开 `app/`，同步依赖并按本机 SDK 配置构建。真机安装包需要自行配置签名。
- 主机回归可从 `firmware/` 运行 `python3 tests/run_host_checks.py --app ../app`。部分脚本依赖 macOS 和默认 DevEco Studio 安装路径。

## 归档范围

归档覆盖 P0–P2。交换机 DHCP Snooping 查询使用只读 SNMP，具体读数取决于型号可用的 MIB。主机回归通过，现场 Snooping 读数待核对。

## 安全提醒

- 源码中保留了固件的默认热点配置：SSID `ESP32-Probe-M2`、密码 `12345678`。请仅在设备首次配置时使用，并尽快通过 App 修改热点密码，避免在不可信网络中长期使用默认口令。
- 部分主机回归测试中的 ESP-IDF 路径为作者本机路径，请按自己的安装位置调整。
