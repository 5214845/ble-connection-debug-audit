# TB_PORT5 原始 HCI 事件重新审计（2026-12-23）

## 结论摘要

此前报告称 TB_PORT5 中没有明确 HCI Disconnection Complete（事件码 0x05），这一结论是错误的。直接读取原始 XML 后确认：

- 共 995 个 XML `<Event>` 节点，时间范围 `2026-12-23T11:54:55.019239300+07:59` 至 `2026-12-23T11:55:36.374018200+07:59`。
- BTHPORT Event ID 402（HCIRAW）共 733 条。
- 找到 **57 条 HCI Disconnection Complete**，载荷全部为 `05 04 00 01 0E 3E`。
- 找到 **57 条 LE Enhanced Connection Complete**，载荷全部为 `3E 1F 0A 00 01 0E 00 00 91 D6 8D 2F 37 28 ...`。
- 其中 56 次 LE Enhanced Connection Complete 后，紧接着在 **76–91 ms** 内出现 Disconnection Complete，中位数 **82 ms**。
- 另有一条 Disconnection Complete 出现在捕获最开始、早于第一条 Connection Complete；最后一条 Connection Complete 出现在捕获结束前约 2.76 秒，期间没有再观察到对应断开。
- 188 条 Host-to-Controller HCI Command（BIP_Type=1）中，未发现 Opcode `0x0406`（HCI_Disconnect）。

因此，TB_PORT5 确实包含 Windows 蓝牙控制器反复报告的连接建立/终止循环；不能再说“没有 ACL 断开证据”或“57 条只是重复的连接完成通知”。但 reason `0x3E` 指向连接建立/同步失败，不能把它解释成普通的 2 秒监督超时，也不能仅凭这一端的 HCI 记录确定 ESP32 是否收到并完成了连接建立。

## 1. 文件来源与解析方法

原始文件来自用户的 `5214845/tbc` 仓库：

- [TB_PORT5_disconnect.xml](https://github.com/5214845/tbc/blob/main/手动上传/蓝牙断连/TB_PORT5_disconnect.xml)
- [TB_USB5_disconnect.xml](https://github.com/5214845/tbc/blob/main/手动上传/蓝牙断连/TB_USB5_disconnect.xml)

逐个解析 XML Event 节点的 Provider、EventID、TimeCreated、BIP_Type、BIP_DataLen 和 BIP_Data。该 XML 没有 `EventRecordID` 字段，因此本报告使用 XML 节点序号定位，不声称已核验 ETW EventRecordID。

Wireshark 的 ETL 解码实现明确将 BIP_Type 映射为 HCI H4 类型：
- 1 = HCI Command，Host 发往 Controller；
- 2 = HCI Event，Controller 发往 Host；
- 3 = ACL received；
- 4 = ACL sent。

参考：[Wireshark extcap/etl.c](https://github.com/wireshark/wireshark/blob/master/extcap/etl.c#L1549-L1586)。

## 2. HCI Disconnection Complete：57 条

全部 57 条的原始载荷完全一致：

```
BIP_Type   = 2
BIP_DataLen = 6
BIP_Data   = 0x050400010E3E
```

按 HCI Event 格式解析：

| 字段 | 值 | 含义 |
|---|---:|---|
| Event Code | `0x05` | HCI_Disconnection_Complete |
| Parameter Length | `0x04` | 4 字节参数 |
| Status | `0x00` | 断开成功发生 |
| Connection Handle | `0x0E01` | 同一连接句柄 |
| Reason | `0x3E` | Connection Failed to be Established / Synchronization Timeout |

Bluetooth Core Specification 对事件码 0x05 的定义是：连接终止时产生该事件；Status 为 0 表示断开已发生，Reason 表示断开原因。Reason 0x3E 的规范名称为“Connection Failed to be Established / Synchronization Timeout”。

规范参考：
- [Bluetooth Core v6.2 — HCI Disconnection Complete](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-62/out/en/host-controller-interface/host-controller-interface-functional-specification.html)
- [Bluetooth Core v7.0 — Controller Error Codes](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core_v7.0/out/en/architecture%2C-change-history%2C-and-conventions/controller-error-codes.html)

**关键解释边界：** `0x3E` 不是 `0x08` Connection Timeout（常见的连接监督超时），也不是 `0x13` Remote User Terminated Connection 或 `0x16` Connection Terminated by Local Host。它指向连接建立/同步阶段失败。它本身不能识别是射频、对端首个连接事件响应、控制器时序还是其他兼容性问题。

## 3. LE Enhanced Connection Complete：57 条

全部 57 条均以以下字节开头，完整载荷相同：

```
3E 1F 0A 00 01 0E 00 00 91 D6 8D 2F 37 28
00 00 00 00 00 00 00 00 00 0C 00 00 00 C8 00 00
```

字段解析：

| 字段 | 值 | 含义 |
|---|---:|---|
| LE Meta Event | `0x3E` | LE Meta Event |
| Subevent | `0x0A` | LE Enhanced Connection Complete |
| Status | `0x00` | Controller 报告连接完成成功 |
| Handle | `0x0E01` | 与断开事件相同 |
| Role | `0x00` | Central（本地 Windows/Intel 控制器） |
| Peer Address Type | `0x00` | Public |
| Peer Address | `28:37:2F:8D:D6:91` | 远端对端 |
| Connection Interval | `0x000C` | 12 × 1.25 ms = 15 ms |
| Peripheral Latency | `0x0000` | 0 |
| Supervision Timeout | `0x00C8` | 200 × 10 ms = 2000 ms |

规范参考：[Bluetooth Core v6.2 — LE Enhanced Connection Complete](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-62/out/en/host-controller-interface/host-controller-interface-functional-specification.html)。

## 4. 连接与断开时间关系

捕获开始的第一条 Disconnection Complete（XML 节点 3）时间为 `11:54:55.029916000`，早于第一条 Connection Complete；它可能属于捕获开始前已存在的连接，不能与捕获内某次 Connection Complete 配对。

其后 56 次 Connection Complete 均有一条后续 Disconnection Complete。延迟统计：

- 最短：76 ms
- 最长：91 ms
- 中位数：82 ms

| 序号 | Connection Complete（+07:59） | 后续 Disconnection Complete（+07:59） | 间隔 ms |
|---:|---|---|---:|
| 1 | 11:54:55.269925000 | 11:54:55.359895800 | 90 |
| 2 | 11:54:56.132924700 | 11:54:56.214899700 | 82 |
| 3 | 11:54:58.263941900 | 11:54:58.344895700 | 81 |
| 4 | 11:54:58.519928000 | 11:54:58.599896800 | 80 |
| 5 | 11:55:00.782109400 | 11:55:00.864916800 | 82 |
| 6 | 11:55:01.474923900 | 11:55:01.554908000 | 80 |
| 7 | 11:55:01.658916200 | 11:55:01.749903500 | 91 |
| 8 | 11:55:02.024918700 | 11:55:02.109911600 | 85 |
| 9 | 11:55:03.851940400 | 11:55:03.939920200 | 88 |
| 10 | 11:55:05.003926200 | 11:55:05.094942800 | 91 |
| 11 | 11:55:05.377942200 | 11:55:05.454912400 | 77 |
| 12 | 11:55:06.002935200 | 11:55:06.084906400 | 82 |
| 13 | 11:55:06.305920900 | 11:55:06.384984800 | 79 |
| 14 | 11:55:06.664096000 | 11:55:06.744919800 | 80 |
| 15 | 11:55:07.067950500 | 11:55:07.149906900 | 82 |
| 16 | 11:55:08.655921700 | 11:55:08.739903500 | 84 |
| 17 | 11:55:08.785922000 | 11:55:08.874938100 | 89 |
| 18 | 11:55:11.134967700 | 11:55:11.214922200 | 80 |
| 19 | 11:55:11.897953300 | 11:55:11.979905500 | 82 |
| 20 | 11:55:12.311985000 | 11:55:12.399903700 | 88 |
| 21 | 11:55:12.489927300 | 11:55:12.579924400 | 90 |
| 22 | 11:55:13.023983000 | 11:55:13.104922900 | 81 |
| 23 | 11:55:13.292993500 | 11:55:13.374913400 | 82 |
| 24 | 11:55:14.026932900 | 11:55:14.109932900 | 83 |
| 25 | 11:55:14.562939100 | 11:55:14.649917700 | 87 |
| 26 | 11:55:14.695929100 | 11:55:14.784915300 | 89 |
| 27 | 11:55:16.219961600 | 11:55:16.299911100 | 80 |
| 28 | 11:55:16.683932200 | 11:55:16.764910200 | 81 |
| 29 | 11:55:16.822926700 | 11:55:16.899921500 | 77 |
| 30 | 11:55:17.298937700 | 11:55:17.379914900 | 81 |
| 31 | 11:55:17.516982000 | 11:55:17.604903600 | 88 |
| 32 | 11:55:18.018951400 | 11:55:18.099905700 | 81 |
| 33 | 11:55:18.365935200 | 11:55:18.444910600 | 79 |
| 34 | 11:55:20.087980000 | 11:55:20.169909500 | 82 |
| 35 | 11:55:20.702951700 | 11:55:20.784909600 | 82 |
| 36 | 11:55:21.105928700 | 11:55:21.189915900 | 84 |
| 37 | 11:55:21.714951200 | 11:55:21.804925400 | 90 |
| 38 | 11:55:22.173958700 | 11:55:22.254907800 | 81 |
| 39 | 11:55:22.934948600 | 11:55:23.019933500 | 85 |
| 40 | 11:55:23.251931300 | 11:55:23.334911100 | 83 |
| 41 | 11:55:24.889927000 | 11:55:24.969917000 | 80 |
| 42 | 11:55:25.869988000 | 11:55:25.959918000 | 90 |
| 43 | 11:55:26.239978800 | 11:55:26.319916400 | 80 |
| 44 | 11:55:26.592928600 | 11:55:26.679918800 | 87 |
| 45 | 11:55:27.663944900 | 11:55:27.744930500 | 81 |
| 46 | 11:55:28.018936900 | 11:55:28.104919100 | 86 |
| 47 | 11:55:28.422976800 | 11:55:28.509912400 | 87 |
| 48 | 11:55:29.246940900 | 11:55:29.334916100 | 88 |
| 49 | 11:55:29.393941100 | 11:55:29.469917500 | 76 |
| 50 | 11:55:29.981958000 | 11:55:30.069926500 | 88 |
| 51 | 11:55:30.247935700 | 11:55:30.324934500 | 77 |
| 52 | 11:55:30.528956800 | 11:55:30.609919300 | 81 |
| 53 | 11:55:30.892025400 | 11:55:30.969920700 | 77 |
| 54 | 11:55:31.390979900 | 11:55:31.479923000 | 89 |
| 55 | 11:55:31.734983700 | 11:55:31.824921400 | 90 |
| 56 | 11:55:33.037953300 | 11:55:33.114982600 | 77 |
| — | 最后一条连接完成：11:55:33.614942000 | 捕获结束：11:55:36.374018200 | 至少约 2759 |

最后一条 Connection Complete 后，文件在约 2.76 秒内未再出现对应的 Disconnection Complete。XML 节点 992 还记录到一条 BIP_Type=3（ACL received）数据包，时间为 `11:55:35.769633600+07:59`。这说明最后一次连接至少在捕获结束前仍有控制器上报的 ACL 接收活动。

## 5. 是否存在 Windows 主动发送 HCI_Disconnect

本文件包含 188 条 BIP_Type=1 HCI Command。Wireshark ETL 解码器将 BIP_Type=1 明确标为 HCI Command，并标记方向为 Host 到 Controller。

解析所有 188 条命令的 Opcode，未发现 `0x0406`（HCI_Disconnect）。因此：

- **当前捕获中没有 Windows Host 显式发送 HCI_Disconnect 命令的证据。**
- 这与 Reason `0x3E` 的连接建立/同步失败语义一致。
- 这不等于证明 Windows 其他软件层从未请求断开；但如果该请求通过标准 HCI_Disconnect 下发，本捕获没有记录到它。

BIP_Type 统计：

| BIP_Type | 数量 | 含义 |
|---:|---:|---|
| 1 | 188 | HCI Command（Host → Controller） |
| 2 | 544 | HCI Event（Controller → Host） |
| 3 | 1 | ACL received |
| 4 | 0 | ACL sent |

## 6. 对 Run #4 / NimBLE 的影响

Run #4 源码快照：[source/run4/BleTransport.cpp](https://github.com/5214845/ble-connection-debug-audit/blob/main/source/run4/BleTransport.cpp)。

源码中的 `ServerCallbacks::onDisconnect(..., int reason)` 将 reason 交给 `BleTransport::onDisconnect_`；后者把 reason 原样转为 uint16_t 存入事件队列。当前构建配置 `ARDUINO_USB_CDC_ON_BOOT=0`，因此受该宏保护的事件日志不会编译进当前构建。

NimBLE-Arduino 2.5.1 的 `NimBLEServer.cpp` 在 GAP Disconnect 事件处理中，将 `event->disconnect.reason` 直接传给应用回调：[NimBLEServer.cpp v2.5.1](https://github.com/h2zero/NimBLE-Arduino/blob/2.5.1/src/NimBLEServer.cpp#L480-L508)。

NimBLE Host 使用 HCI 错误码基值 `0x200`，`BLE_HS_HCI_ERR(x) = 0x200 + x`。因此，如果 ESP32 本地 NimBLE 收到并上报同一个 HCI reason 0x3E，应用层 reason 预期为 `0x23E`（十进制 574），而不是裸值 0x3E。参考：[Apache Mynewt NimBLE ble_hs.h](https://github.com/apache/mynewt-nimble/blob/master/nimble/host/include/host/ble_hs.h)。

但 Windows 端的 HCI reason 不能代替 ESP32 端的回调日志。尚未证明 ESP32 控制器在每次尝试中也建立了连接并收到了相同的断开原因。

## 7. 修正后的判断

### 已证实

1. TB_PORT5 确实记录到 57 条成功状态的 HCI Disconnection Complete 事件。
2. 同一窗口记录到 57 条成功状态的 LE Enhanced Connection Complete 事件。
3. 56 次连接完成后约 80 ms 即出现 reason 0x3E 的断开。
4. 这些不是同一条 ETW 事件被简单复制；它们是不同时间戳的独立 XML Event 节点。
5. 该窗口没有观察到 Host-to-Controller HCI_Disconnect 命令。
6. 该窗口的本地角色是 Central，远端是 BLE 对端；连接间隔 15 ms、监督超时 2 s。

### 仍未知

1. ESP32 外设控制器是否每次都成功进入连接状态。
2. ESP32 是否收到第一批连接事件数据包，或是否漏掉首个/后续连接锚点。
3. 失败原因是射频环境、ESP32 控制器/时序、Intel 控制器/驱动，还是双方互操作问题。
4. 为什么最后一次连接能够维持到捕获结束。
5. 这段 41 秒捕获中的连接失败循环与用户所说的长时间运行后断连，是否为同一触发条件。

### 当前最合理的工作假设

优先调查 **BLE 连接建立后的最初几个连接事件未能稳定同步/交换**，而不是普通监督超时、Console 单纯 GATT 重连或 Windows 显式 HCI_Disconnect。连接间隔为 15 ms，断开约在 80 ms 后发生，且 reason 为 0x3E；这些事实支持“早期连接建立/同步失败”方向，但尚不足以在 ESP32、Intel 控制器、射频之间确定责任方。

## 8. 下一步最有价值的证据

在不修改现有固件行为的前提下，下一步优先级：

1. **ESP32 端同步日志/抓包**：记录每次 onConnect、onDisconnect 的 connHandle 和 reason。若收到同一失败，检查 NimBLE reason 是否为 `0x23E`（574）。
2. **BLE 空中抓包**：围绕 Windows 发起连接后的前 100 ms，检查 CONNECT_IND/AUX_CONNECT_REQ 及随后的首批连接事件是否有 ESP32 响应。
3. **Windows HCI 与 ESP32 日志统一时间线**：确认 Windows 收到 LE Enhanced Connection Complete 后，ESP32 是否也报告连接，以及断开前双方实际交换了哪些链路层包。
4. **最后一次成功连接对照失败尝试**：比较前 80 ms 的空中包、连接参数和双方事件回调。

暂不建议修改连接间隔、监督超时、白名单或固件连接逻辑。先取得双端/空中证据，避免用参数改动掩盖连接建立阶段的真实故障。

---

本报告是对原始 ETW XML 和 Run #4 源码快照的只读审计；没有修改固件、触发 CI、编译或刷机。
