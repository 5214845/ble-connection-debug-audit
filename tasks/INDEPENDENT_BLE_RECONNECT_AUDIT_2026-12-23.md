# 独立 AI 复核任务：TourBox / Navio BLE 反复断连（2026-12-23 补充）

## 任务目标

请独立复核现有仓库中的 Windows ETW 原始记录、Run #4/Run #5 固件源码与既有分析报告，判断 TourBox Elite Plus 模拟设备与 Windows 之间反复断连/重连最可能发生在哪一层，并明确当前证据能证明什么、不能证明什么。

这是一项只读审计。**不得修改固件、不得提交代码、不得触发 CI、不得编译或刷机。** 不要把未经验证的推测写成根因。

## 已知现场事实

1. 用户报告 Windows 电脑蓝牙连接过程与 TourBox BLE 连接均反复断开、重新连接。
2. 反复发生时 Windows 没有播放设备断开提示音。不要把提示音当作断连是否发生的判据；无提示音不能证明 BLE 链路没有断开。
3. 故障笔记本此前从未通过 USB 连接 Navio。设备管理器中的 `USB\\VID_0000&PID_0002` 是 `USB\\DEVICE_DESCRIPTOR_FAILURE` 描述符失败节点，位于 AMD XHC0 PRT1；它与本次 BLE 断连没有已证实的因果关系。请勿将其误认作 Navio。
4. Intel 蓝牙适配器为 `USB\\VID_8087&PID_0029`，位于另一个 USB 控制器 XHC1 PRT4，设备管理器状态 OK。现有 USB ETW 未显示明确控制器复位/移除，但这不排除未捕获的控制器或驱动异常。
5. BLE 对端地址：`28:37:2F:8D:D6:91`。
6. Windows ETW 导出 `TB_PORT5_disconnect.xml` 约 41 秒、995 个事件，其中 57 条重复的 HCIRAW 数据形如：
   `3E 1F 0A 00 01 0E 91 D6 8D 2F 37 28 ...`
   先前解析认为它们疑似 LE Enhanced Connection Complete（subevent 0x0A，status 0，handle 0x0E01），但请独立验证字段布局、事件边界、是否确为连接完成事件，以及重复事件的时间分布。不能直接把 57 条连接完成事件等同于 57 次完整断连。
7. 在已导出的 TB_PORT5 XML 中此前未找到明确的 HCI Disconnection Complete（event code 0x05）。这只表示该导出未包含/未识别到该事件，不代表断连没有发生。
8. `TB_USB5_disconnect.xml` 仅确认 Intel 控制器 VID/PID 信息，没有明确控制器复位或移除事件。
9. Run #4 固件对应 Navio 仓库 commit `4dde81464bd1420d0f53422a81b806494fc5b04`，Actions run ID `51058301993`。固件源码快照及 ETW 证据已放在本审计仓库。
10. Run #4 的 NimBLE 代码中有 `onDisconnect(reason)` 回调、连接事件队列、连接数回退检查与重新广播逻辑；但当前构建的 USB CDC 日志条件编译关闭，不能从现有固件串口日志读取断开 reason。
11. Run #4 的测试路径在启动时进入 pairing mode、跳过 Navio channel bond table 加载，并对特定 FFF1 订阅做隔离处理。请审查这些逻辑是否可能导致连接/订阅状态问题，但不要在没有证据时把它们认定为 BLE 链路断开的原因。
12. Run #5 曾调整连接过滤设置（强制关闭过滤），但用户仍报告长时间运行后出现断连。请核实仓库中 Run #5 的具体源码差异与运行记录；不要仅凭“关闭过滤后仍断连”就排除所有身份、配对或安全状态问题。

## 必须审计的材料

请先检查本仓库：
- `evidence/windows-etw/` 下全部 ETW XML
- `reports/ETW_FINDINGS_2026-12-23.md`
- `tasks/INDEPENDENT_AUDIT_TASK.md`
- `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md`
- 已保存的 Run #4 / Run #5 固件源码快照和相关说明

如有必要，再核对源仓库 `5214845/navio` 对应 commit 和 workflow。所有结论应给出文件路径、事件 ID/时间戳、源码文件及行号或 commit 依据。

## 具体问题

### A. ETW 原始事件重建
- 逐条解析 HCIRAW payload，确认 57 条 `0x3E / 0x0A` 事件的确切含义。
- 按时间排序重建每次连接的状态：连接完成、加密变化、连接参数更新、断开完成、控制器复位/错误等。
- 搜索所有可能的断开证据，不要只搜索字符串 “Disconnection Complete”；检查原始字节、事件 ID、provider、opcode 和 payload。
- 检查是否存在 LE Connection Complete（0x01）、LE Enhanced Connection Complete（0x0A）、Disconnection Complete（0x05）、Encryption Change、LE Connection Update Complete、Hardware Error、Reset 等事件。
- 如果捕获确实缺少断开事件，说明可能是 provider/keyword/level/采集窗口/导出解析造成的盲区，提出最小化补采方案。

### B. Windows 蓝牙与 USB 层
- 对照 BTHPORT、BTHUSB、USB ETW 事件，区分主机 HCI、控制器 USB transport、BLE 链路层事件。
- 明确当前记录能否支持“Intel 控制器复位”“驱动重启”“USB 设备移除”等说法。
- 不要把没有捕获到事件表述为事件绝对没有发生。

### C. Run #4 / Run #5 固件审计
- 精确追踪 NimBLE server 的 onConnect/onDisconnect 回调、事件队列入队/出队、队列溢出处理、connected_ 状态、getConnectedCount() fallback、advertisingWanted_ 与 updateAdvertising_。
- 检查 reject/disconnect 分支、pairingMode_、knownHost、isSelectedHost_、白名单和配对/加密状态。
- 检查是否有代码路径会主动 disconnect、停止广播、deinit BLE、进入深睡眠或造成状态不同步。
- 说明串口日志为何无法提供 reason code，以及在不改变现有工作固件行为的前提下，未来若要取证最小需要增加什么观测点。不要实际改代码。

### D. 竞争性假设与结论
至少比较：
1. ESP32/NimBLE 主动断开；
2. Windows 主机发起断开；
3. BLE 链路监督超时/射频丢包；
4. Intel 控制器/驱动/USB transport 异常；
5. GATT/订阅/Console 应用层重连，而底层 ACL 链路未必断开。

对每个假设列出支持证据、反证、缺失证据和置信度。明确区分“BLE ACL 断开”与“GATT/应用层重新连接”。

## 输出要求

请生成一份独立报告，建议路径：
`reports/INDEPENDENT_BLE_RECONNECT_AUDIT_2026-12-23.md`

报告必须包含：
1. 执行摘要；
2. ETW 事件时间线与原始 payload 解析表；
3. Run #4 / Run #5 源码调用链审计；
4. 竞争性根因假设矩阵；
5. 目前能下的结论与不能下的结论；
6. 最小化下一轮 ETW 采集方案（不依赖 Windows 提示音）；
7. 最小化固件观测方案（只提出建议，不修改代码）；
8. 所有引用的证据路径、commit、行号或事件时间戳。

## 特别要求

- 请独立验证已有报告，不要照抄既有结论。
- 不要重复询问用户已经提供的现场现象。
- 不要把 Windows 没有提示音当成“没有断连”。
- 不要把 57 条连接完成事件简单解释成 57 次断连。
- 不要将 XHC0 PRT1 的描述符失败节点归因于 Navio；该笔记本此前从未连接过 Navio。
- 不要给出未经 ETW/源码证据支持的单一根因。
- 只做只读审计，不执行任何代码修改、构建、CI 或刷机。
