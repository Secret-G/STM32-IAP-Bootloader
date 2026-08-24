# STM32 TCP/UART 双通道 IAP 固件升级系统

基于 **STM32F407ZG、LAN8720A、FreeRTOS、LwIP 和 Qt 6** 实现的嵌入式固件升级系统，支持 **TCP/IP 网络升级** 与 **UART 恢复升级**。

系统采用 **Bootloader + Run APP + A/B 候选镜像槽 + 双 Flag 副本** 的升级架构。Run APP 负责通过 TCP 接收新固件并写入非活动候选槽；Bootloader 负责镜像安装、CRC 校验、试运行确认、失败回滚和 APP 跳转。UART 通道由 Bootloader 独立提供，在 APP 无法正常运行时仍可恢复设备。

PC 端提供 Qt 图形化 IAP 上位机，支持固件选择、版本管理、UART/TCP 连接、分包发送、ACK/NACK、超时重传、进度显示以及 TCP 升级后的设备重连与稳定性确认。

> 当前状态：第一版核心功能已经完成，并通过完整 TCP/UART 升级、自动安装、试运行确认、失败回滚、传输中断重新升级等流程验证。

---

## 1. 项目特性

- STM32F407ZG Bootloader + Run APP 架构
- TCP/IP 网络升级与 UART 恢复升级
- Qt 6 图形化 IAP 上位机
- Run APP 与 A/B 候选镜像槽物理分离
- 根据 `active_slot` 自动选择非活动候选槽
- START / DATA / END 分阶段升级协议
- CRC16-Modbus 单帧校验与完整 BIN 校验
- ACK / NACK 应答、超时重传和重复应答处理
- TCP 拆包、粘包、半包、连续多帧及帧头前异常字节处理
- DATA 序号检查、重复 DATA 幂等处理和重复 END 应答
- Flash 写成功后才推进包序号与已接收长度
- 固件版本检查，允许同版本重装并拒绝低版本降级
- `IDLE → PENDING → INSTALLING → TRIAL → ROLLBACK` 生命周期管理
- Trial Confirm 试运行确认与失败自动回滚
- Flag 双副本、结构 CRC 和 Sequence 选择机制
- 擦除目标槽前先使旧镜像信息失效
- Bootloader 安装前后对固件执行完整 CRC 校验
- TCP 传输中断后释放升级会话，可从 START 重新升级
- TCP 升级完成后设备自动复位，Qt 自动等待设备重新上线
- APP 与 Bootloader 分别编译复用 Firmware Update Core 公共源码

---

## 2. 系统总体架构

![STM32 TCP/UART 双通道 IAP 系统架构](doc/images/system-architecture.svg)

### 2.1 PC / Qt IAP 上位机

- 加载 BIN 固件并计算文件大小与 CRC
- 输入并编码四段式固件版本号
- 封装 START / DATA / END 协议帧
- 解析 ACK / NACK 及附加返回值
- 管理 UART 与 TCP 两种通信接口
- 执行超时重传、进度显示和异常恢复
- TCP 升级完成后自动重连并观察连接稳定性

### 2.2 Run APP

Run APP 固定运行在 `0x08020000`，同时承担正常业务和网络升级辅助职责：

- FreeRTOS 业务任务和设备控制
- STM32 Ethernet MAC、LAN8720A 与 LwIP 网络通信
- TCP Server 与升级协议接入
- APP Update Control 升级会话状态机
- 非活动 A/B 候选槽擦除和写入
- 完整 BIN CRC 校验与 Pending 状态提交
- 候选固件 Trial 试运行确认

Run APP 不擦写当前正在执行的 Run 区，只能写入非活动候选槽。

### 2.3 Bootloader

MCU 每次上电或复位后首先运行 Bootloader。Bootloader 根据 Flag 状态决定后续动作：

- 无安装任务时校验并跳转 Run APP
- 有 Pending 镜像时从 A/B 候选槽安装到 Run 区
- 安装前后执行镜像 CRC 校验
- 管理 Trial 试运行、成功确认和失败回滚
- 保留独立 UART 恢复升级入口

### 2.4 Firmware Update Core

APP 与 Bootloader 共享以下源代码，但这些源码会分别编译进两个固件，不是 APP 在运行时调用 Bootloader 地址中的函数：

| 模块 | 主要职责 |
|---|---|
| `boot_protocol` | 协议组帧、逐字节接收、字段解析与应答帧构造 |
| `boot_flash` | STM32内部 Flash 扇区映射、擦除与写入 |
| `boot_cache` | 非字对齐数据缓存和最终刷新 |
| `boot_flag` | 镜像信息、安装状态、双副本与事务序号管理 |
| `boot_crc` | 协议帧、固件镜像和 Flag 结构 CRC16-Modbus 校验 |

---

## 3. 硬件与软件平台

### 3.1 硬件平台

| 项目 | 配置 |
|---|---|
| MCU | STM32F407ZG，Cortex-M4，1 MB Internal Flash |
| Ethernet PHY | LAN8720A |
| Ethernet接口 | RMII |
| 物理链路 | STM32 ETH MAC ↔ RMII ↔ LAN8720A ↔ RJ45 |
| UART | STM32 USART + CH340/CP210x 等 USB-UART 转换器 |
| 调试接口 | SWD + 调试串口 |

### 3.2 软件平台

| 项目 | 配置 |
|---|---|
| MCU框架 | STM32 HAL |
| RTOS | FreeRTOS |
| 网络协议栈 | LwIP Netconn API |
| MCU IDE | Keil MDK |
| MCU编译器 | Arm Compiler 6（AC6） |
| PC上位机 | Qt 6.5、C++、CMake |
| Qt模块 | Widgets、SerialPort、Network |

> 如果命令行编译时出现 `L6050U` 代码量授权限制，应先检查 Build Output 第一行显示的实际 AC6 版本，确认没有误用旧版工具链。

---

## 4. Flash 内存规划

<!-- TODO(image): 插入 STM32F407ZG Internal Flash 分区图 -->

| 区域 | 地址范围 | 容量 | 作用 |
|---|---|---:|---|
| Bootloader | `0x08000000 ~ 0x0800FFFF` | 64 KB | 启动决策、安装、回滚和 UART 恢复升级 |
| Flag Copy 0 | `0x08010000 ~ 0x0801FFFF` | 64 KB | 升级状态副本0 |
| Run APP | `0x08020000 ~ 0x0805FFFF` | 256 KB | MCU当前实际执行的 APP 镜像 |
| APP Slot A | `0x08060000 ~ 0x0809FFFF` | 256 KB | 候选或备份固件镜像 A |
| APP Slot B | `0x080A0000 ~ 0x080DFFFF` | 256 KB | 候选或备份固件镜像 B |
| Flag Copy 1 | `0x080E0000 ~ 0x080FFFFF` | 128 KB | 升级状态冗余副本1 |

APP工程必须保持以下配置：

```text
Link Address : 0x08020000
IROM Size    : 0x00040000
VTOR Offset  : 0x00020000
```

Flash中的 Slot A / Slot B 不代表必须维护两套 APP 源码。通常只需要一个经过验证的 APP 工程模板，通过不同版本构建不同 BIN；A/B 只是固件镜像的存储槽位。

---

## 5. 双通道升级流程

### 5.1 TCP/IP 网络升级

<!-- TODO(image): 插入 TCP 网络升级流程图 -->

```text
Qt IAP
  → TCP/IP
  → LwIP TCP Server
  → Boot Protocol逐字节接收器
  → APP Update Control
  → 擦除并写入非活动Slot
  → 完整BIN CRC校验
  → 写入Pending状态
  → END ACK
  → 软件复位
  → Bootloader安装到Run区
```

APP在 START 阶段确定非活动槽并完成擦除，在 DATA 阶段按序写入固件，在 END 阶段刷新缓存、校验整个 BIN 并提交 Pending。只有相应阶段完全成功后才返回 ACK。

### 5.2 UART 恢复升级

<!-- TODO(image): 插入 UART 恢复升级流程图 -->

```text
Qt IAP
  → USB-UART
  → STM32 USART
  → Bootloader UART升级入口
  → Boot Protocol
  → A/B候选槽
  → 设置Pending
  → 安装到Run区
```

该通道不依赖 FreeRTOS、LwIP 或 Run APP，可在 APP 损坏、网络不可用或网络升级失败时作为恢复入口。

---

## 6. 升级协议

### 6.1 通用帧格式

```text
SOF(2B) | CMD(2B) | TOTAL_LEN(2B) | DATA(NB) | RESERVE(4B) | CRC16(2B)
```

| 字段 | 长度 | 说明 |
|---|---:|---|
| SOF | 2 B | 固定帧头 `AA 55` |
| CMD | 2 B | 命令码，小端格式 |
| TOTAL_LEN | 2 B | 完整协议帧长度，小端格式 |
| DATA | N B | 命令数据，最大256字节 |
| RESERVE | 4 B | 版本、包序号、包总数或应答附加值 |
| CRC16 | 2 B | CRC16-Modbus帧校验 |

固定字段共12字节，因此协议帧最大长度为 `12 + 256 = 268` 字节。

### 6.2 核心命令

| 命令 | 命令码 | DATA | RESERVE |
|---|---:|---|---|
| START | `0x0002` | 目标槽、BIN大小、BIN CRC | 固件版本 |
| DATA | `0x0003` | 最多256字节BIN数据 | 当前包序号，从0开始 |
| END | `0x0004` | 无 | DATA总包数 |
| ACK | `0x8000` | 原命令与成功结果码 | 与请求对应的附加值 |
| NACK | `0x8001` | 原命令与错误结果码 | 状态、期望序号或实际计数 |

START支持 `UPDATE_AUTO`，由设备根据 `active_slot` 自动选择非活动候选槽。

### 6.3 ACK / NACK 返回值

ACK/NACK应答帧固定为16字节。应答 DATA 保存原请求命令和处理结果，RESERVE根据场景返回：

- START成功：STM32实际选择的目标槽
- 状态错误：当前升级状态
- 固件过大：声明的固件大小
- DATA成功：成功接收的包序号
- 序号错误：STM32期望的包序号
- DATA过长：当前剩余可接收字节数
- END包数错误：实际成功接收包数
- END大小错误：实际接收字节数

### 6.4 主要错误码

| 错误码 | 含义 |
|---:|---|
| `0x0001` | 帧长度、命令或帧CRC错误 |
| `0x0002` | 当前状态不允许处理该命令 |
| `0x0003` | 固件超过目标区域容量 |
| `0x0004` | DATA包序号错误 |
| `0x0005` | DATA超过声明的剩余长度 |
| `0x0006` | Flash擦除、写入或缓存刷新失败 |
| `0x0007` | END声明的包总数错误 |
| `0x0008` | 实际接收大小与START声明不一致 |
| `0x0009` | 完整BIN CRC校验失败 |
| `0x000A` | 不支持的命令 |
| `0x000B` | 固件版本不符合升级策略 |

---

## 7. 状态机设计

### 7.1 APP升级会话状态机

<!-- TODO(image): 插入 APP Update Control 状态机 -->

```text
IDLE
  └─ START成功 → RECEIVING
                     ├─ DATA按序接收 → RECEIVING
                     ├─ END校验成功 → READY
                     └─ Flash/协议错误 → ERROR
```

关键规则：

- 只有 `IDLE` 状态接受新的 START。
- DATA只有写入Flash成功后才增加 `received_size` 和 `expected_sequence`。
- 收到上一包的重复 DATA 时重新返回 ACK，但不重复写入、不重复计数。
- `READY` 状态收到相同 END 时重新返回 ACK，不重复设置 Pending。
- TCP连接在接收阶段断开时调用 `AppUpdate_Abort()`，释放当前会话并回到可重新升级状态。

### 7.2 Bootloader安装状态机

<!-- TODO(image): 插入 Bootloader Pending / Trial / Rollback 状态机 -->

```text
IDLE
  → PENDING
  → INSTALLING
  → TRIAL_READY
  → TRIAL_RUNNING
      ├─ APP确认成功 → IDLE
      └─ APP未确认   → ROLLBACK → IDLE
```

- `active_slot`：最后一次通过试运行确认的可靠版本。
- `pending_slot`：当前待安装或正在试运行的候选版本。
- 安装或回滚过程中发生复位时，Bootloader根据持久化状态重新执行对应操作。
- 第一次安装且不存在旧的 `active_slot` 时，试运行失败将放弃候选镜像并停留在Bootloader等待恢复升级。

---

## 8. Trial试运行与回滚

<!-- TODO(image): 插入 Trial Confirm 与 Rollback 详细流程图 -->

```text
Bootloader写入TRIAL_REQUEST
  → 跳转候选Run APP
  → APP识别试运行请求
  → APP持续运行约3秒
  → 写入CONFIRMED确认口令
  → 软件复位
  → Bootloader重新读取确认口令
  → 再次校验Run区
  → pending_slot升级为active_slot
```

如果候选 APP 未留下确认口令便再次复位，Bootloader会从最后可靠的 `active_slot` 恢复旧固件到 Run 区。

> 当前试运行条件以规定时间内持续运行和看门狗正常为基础，后续可以扩展为网络任务、业务任务、关键外设等多项健康状态联合确认。

---

## 9. 可靠性设计

### 9.1 双Flag副本

Flag信息包含 Magic、结构版本、Sequence、镜像信息、active/pending槽位、安装状态和结构CRC。启动时分别检查两个副本的合法性，并选择有效且 Sequence 更新的副本。

### 9.2 镜像失效优先

擦除目标候选槽之前，先将该槽镜像信息标记为无效。即使擦除或接收过程中断电，残缺镜像也不会被当作可安装固件。

### 9.3 Flash写入推进原则

- START只有完成Flag初始化、目标选择和Flash擦除后才ACK。
- DATA只有写入成功后才推进序号与接收长度。
- END只有缓存刷新、包数检查、大小检查、整包CRC和Pending写入全部成功后才ACK。
- 同一时间只允许一个升级会话操作Flash。

### 9.4 网络传输鲁棒性

- 使用逐字节协议接收器处理TCP字节流边界。
- 支持拆包、粘包、半包、连续多帧和帧头前异常字节恢复。
- Qt每发送一帧便等待对应ACK，超时后重发同一帧。
- STM32对重复DATA和重复END执行幂等应答。
- 传输中途断线时STM32终止当前升级会话，Qt清空当前进度并提示用户重新开始。

### 9.5 看门狗与Flash耗时

STM32F407大扇区擦除可能产生明显阻塞，因此START超时和IWDG时间必须覆盖最坏擦除时间。耗时Flash操作前后需要按设计喂狗，避免把正常擦除误判为系统失效。

---

## 10. 网络参数

| 设备 | 参数 |
|---|---|
| PC | `192.168.10.1/24` |
| STM32 | `192.168.10.2/24` |
| TCP Server | `192.168.10.2:5000` |

PC与STM32应处于同一网段。开始升级前，建议先确认能够Ping通设备并建立TCP连接。

---

## 11. Qt上位机

<!-- TODO(image): 插入 Qt IAP 上位机主界面截图 -->

Qt上位机支持：

- 扫描、打开和关闭串口
- 输入目标IP与TCP端口
- 加载BIN并显示大小和CRC
- 输入固件版本号
- TCP/UART通信通道选择
- START / DATA / END自动发送
- ACK/NACK解析和错误提示
- 单包超时重传
- 升级进度、包序号和日志显示
- TCP升级完成后的设备断线等待
- 每秒重连，最多尝试30次
- 重连成功后执行5秒稳定连接观察
- 传输中断时清空升级进度并提示重新开始

---

## 12. 工程目录

```text
bootloder_02/
├─ Common/
│  └─ FirmwareUpdate/          # APP与Bootloader共享的升级基础源码
│     ├─ boot_protocol/
│     ├─ boot_flash/
│     ├─ boot_cache/
│     ├─ boot_flag/
│     └─ boot_crc/
├─ Boot_Loader/                # Bootloader、UART恢复升级、安装与回滚
├─ A-APP-1/                    # 当前主要Run APP工程
├─ B-APP-1/                    # 用于不同APP版本构建和升级验证
├─ QT_IAP/                     # Qt 6 IAP上位机
├─ doc/
│  ├─ Excalidraw/              # 流程图源文件
│  ├─ images/                  # README图片和Draw.io源文件
│  └─ pdf/                     # 设计流程PDF
└─ README.md
```

---

## 13. 编译与使用

### 13.1 编译Bootloader

1. 使用Keil MDK打开 `Boot_Loader/MDK-ARM/Boot_Loader.uvprojx`。
2. 确认使用Arm Compiler 6工具链。
3. 编译Bootloader并检查Build Output中的实际编译器版本。
4. Bootloader链接地址保持为 `0x08000000`。

### 13.2 编译Run APP

1. 使用Keil MDK打开 `A-APP-1/MDK-ARM/A-APP-1.uvprojx`。
2. 确认链接地址为 `0x08020000`，区域大小为 `0x00040000`。
3. 确认 `VECT_TAB_OFFSET = 0x00020000`。
4. 保持IWDG和 `App_TrialInit()` 正常启用。
5. 生成用于升级的BIN文件。

### 13.3 编译Qt上位机

1. 使用Qt Creator打开 `QT_IAP/CMakeLists.txt`。
2. 选择Qt 6.5或兼容工具链。
3. 确认已安装Widgets、SerialPort和Network模块。
4. 配置CMake后构建并运行 `PC_IAP`。

### 13.4 TCP升级

1. 配置PC静态IP为 `192.168.10.1/24`。
2. 确认设备可Ping通，并连接 `192.168.10.2:5000`。
3. 选择按 `0x08020000` 正式链接生成的BIN。
4. 输入固件版本并开始升级。
5. 等待START擦除、DATA传输和END校验完成。
6. 设备自动复位，由Bootloader安装并启动候选APP。
7. Qt等待设备重新上线，连接稳定后显示升级完成。

### 13.5 UART恢复升级

1. 连接Bootloader使用的USB-UART接口。
2. 在Qt上位机中选择串口和波特率。
3. 使设备进入Bootloader UART升级等待流程。
4. 选择BIN、填写版本并开始升级。
5. Bootloader完成接收、校验、安装和APP跳转。

---

## 14. 已验证功能

<!-- TODO(image): 插入完整TCP升级与设备重新上线截图 -->

<!-- TODO(image): 插入UART恢复升级截图 -->

<!-- TODO(image): 插入试运行失败回滚日志截图 -->

- LAN8720A + RMII + LwIP稳定Ping
- TCP Server连接和双向收发
- TCP协议拆包、粘包、半包、连续多帧和异常前导字节处理
- START / DATA / END协议解析和ACK/NACK响应
- TCP完整BIN传输、Flash写入和整包CRC校验
- 自动选择非活动槽并写入Pending状态
- Bootloader自动安装候选镜像到Run区
- 新版本Trial试运行、成功确认和重新启动
- Trial未确认时自动恢复最后可靠版本
- Qt升级后自动重连和稳定连接判断
- DATA阶段中断后保留原活动版本，并可从START重新升级
- TCP中途断线后STM32释放升级会话，Qt清空进度并提示重新开始
- UART恢复升级完整流程

---

## 15. 当前限制与后续优化

- TCP传输中断后采用从START重新升级，暂未实现断点续传。
- 当前一次只允许一个客户端和一个升级会话操作Flash。
- Trial健康确认目前以运行时间和看门狗为主，可扩展为多任务健康投票。
- 可继续补充Flag双副本写入瞬间的精确掉电注入测试。
- 可继续补充长时间循环升级、随机断电和网络抖动压力测试。
- 可增加固件签名或公钥验签，提升固件真实性与防篡改能力。
- 可增加传输加密、设备身份认证和升级权限控制。

---

## 16. 设计原则总结

- Bootloader每次复位先运行，但通常只需要烧写一次。
- APP只负责接收新固件并写入非活动候选槽，不擦写正在执行的Run区。
- Bootloader是安装、试运行确认和回滚的唯一决策者。
- A/B代表Flash中的镜像槽位，不代表必须维护两套APP源码。
- 通信链路与升级核心解耦，TCP和UART可以复用同一套协议及Flash基础能力。
- 所有关键状态必须先持久化，再执行可能被掉电打断的Flash操作。

