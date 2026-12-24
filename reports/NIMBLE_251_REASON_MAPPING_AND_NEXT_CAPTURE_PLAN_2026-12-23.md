# NimBLE 2.5.1 reason 映射核验与下一步取证方案（2026-12-23）

## 目的

承接 `TB_PORT5_HCI_REANALYSIS_2026-12-23.md`，核验 Windows 端 HCI Disconnection Complete reason `0x3E` 若在 ESP32-S3 NimBLE Host 侧出现，Run #4 应用层 `onDisconnect(..., int reason)` 会收到什么值；并确定当前固件是否已经输出该值。

本报告只读检查公开源码与已存档 Run #4 源码/构建配置，不修改代码、不编译、不刷机。

## 1. NimBLE-Arduino 2.5.1 的准确映射

PlatformIO 配置明确锁定 `h2zero/NimBLE-Arduino@2.5.1`。GitHub tag `2.5.1` 指向 commit：

```
5ae2c43f62c5a588a25c1de68f7d17b6f3b75adb
```

源码链路：

1. NimBLE HCI Event handler 解析 HCI Disconnection Complete，并调用 `ble_gap_rx_disconn_complete(ev)`。
2. 在 `src/nimble/nimble/host/src/ble_gap.c` 的 `ble_gap_rx_disconn_complete()` 中，若 HCI status 为 0，调用：
   ```c
   ble_gap_conn_broken(handle, BLE_HS_HCI_ERR(ev->reason));
   ```
3. `src/nimble/nimble/host/include/host/ble_hs.h` 定义：
   ```c
   #define BLE_HS_ERR_HCI_BASE 0x200
   #define BLE_HS_HCI_ERR(x) ((x) ? BLE_HS_ERR_HCI_BASE + (x) : 0)
   ```
4. `ble_gap_conn_broken()` 把 reason 放入 `BLE_GAP_EVENT_DISCONNECT`。
5. `src/NimBLEServer.cpp` 的 `handleGapEvent()` 将 `event->disconnect.reason` 原样传给：
   ```cpp
   pServer->m_pServerCallbacks->onDisconnect(pServer, peerInfo,
                                               event->disconnect.reason);
   ```

因此，若 ESP32 本机 NimBLE Host 收到 HCI Disconnection Complete，且 reason 为 `0x3E`、status 为 0，则 Run #4 的 NimBLE Server callback 预期收到：

```
0x200 + 0x3E = 0x23E = 574
```

这是基于 NimBLE-Arduino 2.5.1 源码的确定映射，不再只是推测。

源码链接：
- [2.5.1 tag](https://github.com/h2zero/NimBLE-Arduino/tree/2.5.1)
- [ble_gap.c — disconnect reason mapping](https://github.com/h2zero/NimBLE-Arduino/blob/2.5.1/src/nimble/nimble/host/src/ble_gap.c#L1643-L1664)
- [ble_hs.h — HCI error base](https://github.com/h2zero/NimBLE-Arduino/blob/2.5.1/src/nimble/nimble/host/include/host/ble_hs.h#L171-L176)
- [NimBLEServer.cpp — callback forwarding](https://github.com/h2zero/NimBLE-Arduino/blob/2.5.1/src/NimBLEServer.cpp#L477-L510)

## 2. 重要限制：ESP32 端不一定会收到相同的应用层回调

`ble_gap_conn_broken()` 首先尝试通过 connection handle 查找 Host 内部的连接快照。如果找不到连接记录，会直接返回，不会派发 `BLE_GAP_EVENT_DISCONNECT`。

这意味着：
- 如果 ESP32 Host 确实建立了对应连接，并收到 HCI Disconnect Complete reason 0x3E，应用回调预期为 574。
- 如果 ESP32 控制器/Host 没有成功建立或登记连接，Windows 端出现 LE Enhanced Connection Complete 并不能保证 ESP32 应用一定收到 `onConnect` 或 `onDisconnect`。
- 因此必须同时记录 `onConnect` 与 `onDisconnect`，不能只等待 disconnect reason。

这也是为什么空中抓包或 ESP32 控制器层 HCI trace 在某些情况下仍有价值。

## 3. Run #4 当前构建没有可用的连接 reason 日志

Run #4 源码：
- [BleTransport.cpp](https://github.com/5214845/navio/blob/4dde81464bd1420d0f53422a81b806494fc5b04/src/hid/BleTransport.cpp)
- [platformio.ini](https://github.com/5214845/navio/blob/4dde81464bd1420d0f53422a81b806494fc5b04/platformio.ini)

确认：
- `ServerCallbacks::onConnect()` 只把连接事件放入 FreeRTOS queue。
- `ServerCallbacks::onDisconnect(..., reason)` 只把 handle/reason 放入 queue。
- `poll()` 中用于打印 BLE 事件和 reason 的日志受 `#if ARDUINO_USB_CDC_ON_BOOT` 包裹。
- Run #4 的 `env:navio_chron` 设置 `-DARDUINO_USB_CDC_ON_BOOT=0`，`tourbox_dual_test` 继承该配置。
- 所以这些连接事件/断开 reason 日志在 Run #4 当前构建中不会编译进固件。现有 Run #4 二进制不能直接提供这项应用层 reason 证据。

另外，`ble_diag` 环境并非直接可替代的同目标诊断固件：它切换 USB 模式/CDC 设置，且没有自动继承 `NAVIO_TOURBOX_TEST=1` 的 TourBox Elite Plus 身份路径。不能建议用户直接刷 `ble_diag` 来验证当前问题。

## 4. 下一步取证建议（不立即执行）

### A. 先准备最小诊断构建设计

目标是以 Run #4 `tourbox_dual_test` 为行为基线，不改 BLE 广播、连接参数、白名单、配对、安全配置、服务/特征或 USB 协议，只增加只读诊断输出。

最少记录字段：
- 统一递增事件序号；
- `millis()` 时间戳；
- 事件名：`onConnect` / `onDisconnect` / `onReset` / queue overflow；
- connection handle；
- peer address 和 address type；
- disconnect reason 十进制与十六进制；
- 若能从 NimBLE API 可靠取得，再记录连接 interval / latency / supervision timeout。

日志应在 NimBLE callback 中立即复制必要字段到诊断队列，避免在回调中执行长时间串口 I/O；由主循环/专用任务输出。诊断事件队列要有 dropped counter，且每次输出时报告累计丢失数量。

### B. 先确定日志出口，避免意外改变 USB 身份

当前 Run #4 构建的 USB 配置与 `ble_diag` 不同。诊断输出路线应先确认：
- 若板上 UART0 GPIO43/44 可接出，可考虑 UART0 外接 USB-TTL；这通常能最大程度避免更改 USB 设备接口配置。
- 若只能使用板载 USB-Serial/JTAG，需要评估将 USB mode 切换到 Serial/JTAG 的影响；这会改变电脑看到的 USB 接口，不应默认视为无影响。
- 不应直接用普通 USB CDC 输出替代，除非先确认不会影响用户当前 USB/CDC 目标。

### C. 同步复现

同一轮测试：
1. Windows 侧重新采集 BTHPORT HCI ETW，确保包含 BIP_Type=1/2 以及 LE Connection Complete / Disconnection Complete。
2. ESP32 侧保存完整诊断日志。
3. 开始测试前记录一个共同标记（例如两端同时打印/记录开始时间和序号）。
4. 比较 Windows 每次 handle 0x0E01 的连接完成/断开，与 ESP32 是否出现对应 onConnect/onDisconnect：
   - ESP32 onConnect + onDisconnect reason 574：ESP32 Host 也观察到同一 HCI reason 0x3E。
   - Windows 有 57 轮而 ESP32 没有对应 onConnect：优先查连接建立/控制器/射频过程，不能只在应用层回调找答案。
   - ESP32 有 onConnect 但没有 onDisconnect：检查 ESP32 侧 HCI event capture、回调队列/系统 reset，以及两端捕获窗口是否对齐。
   - ESP32 出现其他 reason：按 2.5.1 映射逐项解码，避免直接套用 Windows 端 reason。

### D. 仅在双端日志不足时再考虑空中抓包

对齐 Windows 与 ESP32 时间线后，若仍无法判断 Peripheral 是否收到最初几个连接事件，再使用能跟踪同一 BLE 连接的空中 sniffer。必须确认 sniffer 已同步到该连接的 access address/channel hopping；没有跟踪到数据不能作为“空中没有包”的证据。

## 5. 当前决策

- 已完成：原始 Windows HCI 事件重审；NimBLE-Arduino 2.5.1 reason 映射核验；Run #4 现有日志能力检查。
- 下一项：只读确定硬件上可用的日志出口，然后准备最小诊断构建方案。
- 暂不执行：修改 BLE 行为参数、改白名单、改配对/安全设置、编译或刷机。

任何诊断编译前，仍需先向用户明确 target、源文件/宏变更、USB 行为影响、日志出口和风险，并等待用户明确授权。
