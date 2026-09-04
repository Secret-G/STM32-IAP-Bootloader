# TCP / UART IAP 协议详解

[返回项目主页](../README.md)

TCP 和 UART 共用帧格式、CRC 与命令定义。TCP 由 Run APP 处理，UART 由 Bootloader 处理；传输完成后均提交 Pending，由 Bootloader 安装与试运行。

本文按当前代码整理。主要实现见 [协议定义](../Common/FirmwareUpdate/boot_protocol/boot_protocol.h)、[协议解析](../Common/FirmwareUpdate/boot_protocol/boot_protocol.c)、[APP 会话](../A-APP-1/Drivers/BSP/app_update/app_update.c)、[Bootloader](../Boot_Loader/Drivers/BSP/int_bootloader.c) 和 [Qt 组帧](../QT_IAP/bootprotocol.cpp)。

## 1. 通用帧格式

```text
SOF (2) | CMD (2) | TOTAL_LEN (2) | DATA (N) | RESERVE (4) | CRC16 (2)
```

除固定字节序列 SOF 外，多字节数值均采用小端序。偏移从 0 开始，长度单位为字节。

| 字段 | 偏移 | 长度 | 含义 |
| --- | ---: | ---: | --- |
| SOF | 0 | 2 | 固定字节 `AA 55` |
| CMD | 2 | 2 | 命令码 |
| TOTAL_LEN | 4 | 2 | 整帧长度，包含 SOF 和 CRC |
| DATA | 6 | N | 命令数据 |
| RESERVE | 6 + N | 4 | 按命令解释为版本、序号或附加值 |
| CRC16 | 10 + N | 2 | 前面所有字节的 CRC16 |

固定开销为 12 字节；DATA 最多 256 字节，整帧最大 268 字节。

### CRC 规则

采用 CRC16-Modbus：初始值 `0xFFFF`，右移算法，多项式 `0xA001`，无最终异或，结果按小端序发送。

- **帧 CRC**：覆盖从 SOF 到 RESERVE 的全部字节，不包含末尾 CRC 字段。
- **镜像 CRC**：覆盖 BIN 的真实文件字节，不包含 Flash 对齐时补入的 `0xFF`。

两者使用相同算法，但覆盖范围不同。实现见 [boot_crc.c](../Common/FirmwareUpdate/boot_crc/boot_crc.c)。CRC 检测数据损坏，不提供固件身份认证。

## 2. 命令与长度

| 命令 | CMD | DATA 长度 | 整帧长度 | RESERVE |
| --- | --- | ---: | ---: | --- |
| START | `0x0002` | 7 | 19 | 固件版本 |
| DATA | `0x0003` | 1～256 | 13～268 | 从 0 开始的包序号 |
| END | `0x0004` | 0 | 12 | DATA 总包数 |
| ACK | `0x8000` | 4 | 16 | 成功附加值 |
| NACK | `0x8001` | 4 | 16 | 错误附加值 |

头文件还预留了 `GET_VERSION (0x0001)`、`CHECK_UPDATE (0x0005)` 和 `JUMP_APP (0x0006)`。当前升级处理流程未实现这些命令，枚举存在不代表功能可用。

## 3. START：建立升级会话

| 字段 | 整帧偏移 | 长度 | 内容 |
| --- | ---: | ---: | --- |
| target | 6 | 1 | `1 = A`、`2 = B`、`3 = AUTO` |
| image_size | 7 | 4 | BIN 真实字节数 |
| image_crc | 11 | 2 | BIN 整体 CRC16 |
| image_version | 13 | 4 | RESERVE 中的四段式版本 |
| frame_crc | 17 | 2 | START 帧 CRC16 |

版本 `V1.2.3.4` 打包为 `0x01020304`，在线上传输为 `04 03 02 01`。当前策略拒绝版本 0 和低于可靠版本的镜像，允许同版本重新安装。

Qt 当前发送 AUTO。设备根据 `active_slot` 选择非活动槽，首次无 active 时选择 A；不能把 target 字段理解为允许上位机任意覆盖可靠活动槽。START 成功 ACK 返回实际选择的槽位。

处理流程：校验参数和版本 → 选择目标 → 使目标旧镜像信息失效 → 擦除目标槽 → 初始化接收上下文 → ACK。单个槽容量为 256 KB。

## 4. DATA：顺序传输

DATA 字段携带 1～256 字节原始 BIN 内容，RESERVE 携带从 0 开始的包序号。

接收端检查状态、期望序号和剩余长度，调用写入缓存；处理成功后才推进期望序号与累计长度，再返回 ACK。Flash 以 4 字节对齐写入，不足 4 字节的尾部可暂存在 RAM。

因此，DATA ACK 表示本包已被接收并通过当前写入/缓存处理，不能单独视为整份镜像已持久化完成。尾部刷新和整包校验由 END 完成。实现见 [boot_cache.c](../Common/FirmwareUpdate/boot_cache/boot_cache.c)。

## 5. END：完成接收与提交

END 不携带 DATA，RESERVE 为发送的 DATA 总包数。

处理顺序：核对总包数 → 核对实际接收长度 → 刷新尾部缓存 → 校验槽内 BIN CRC → 提交 Pending → 返回 ACK → 安排复位。

尾部写入按需补 `0xFF`，镜像大小与 CRC 仍以真实 BIN 为准。END ACK 表示接收和 Pending 提交成功，**不表示新 APP 已经通过 Trial**。安装、确认或回滚发生在后续启动流程。

## 6. ACK / NACK

应答固定为 16 字节：

| 字段 | 整帧偏移 | 长度 | 含义 |
| --- | ---: | ---: | --- |
| request_cmd | 6 | 2 | 被应答的请求命令 |
| result | 8 | 2 | `0x0000` 成功，其他值为错误码 |
| value | 10 | 4 | RESERVE 附加值 |
| frame_crc | 14 | 2 | 应答帧 CRC16 |

上位机需要匹配原请求命令及对应附加值，不能把任意 ACK 当作当前帧成功。

| 请求 / 结果 | value 的典型含义 |
| --- | --- |
| START 成功 | 实际目标槽位 |
| DATA 成功 | 已接收的本包序号 |
| END 成功 | 已接收 DATA 总包数 |
| 状态错误 | 当前会话状态，具体取值按处理分支 |
| 镜像过大 | START 声明的大小 |
| 序号错误 | 接收端期望序号 |
| DATA 超长 | 剩余允许接收字节数 |
| END 包数错误 | 实际接收包数 |
| END 长度错误 | 实际接收字节数 |
| 镜像 CRC 错误 | 接收端计算的 CRC |
| Flash 错误 | 底层 HAL 状态 |
| 版本错误 | 当前可靠版本 |

value 是命令和错误分支相关的诊断值，不能统一解释为序号。

## 7. 错误码

| 值 | 名称 | 含义 |
| --- | --- | --- |
| `0x0001` | FRAME_ERROR | 帧格式、长度或帧 CRC 错误 |
| `0x0002` | STATE_ERROR | 当前状态不允许该命令 |
| `0x0003` | IMAGE_TOO_LARGE | 镜像超过目标容量 |
| `0x0004` | SEQUENCE_ERROR | DATA 序号与期望不符 |
| `0x0005` | DATA_TOO_LARGE | DATA 超过声明的剩余长度 |
| `0x0006` | FLASH_ERROR | 擦除、写入或缓存刷新失败 |
| `0x0007` | PACKET_COUNT_ERROR | END 总包数不符 |
| `0x0008` | IMAGE_SIZE_ERROR | 实际接收长度与 START 不符 |
| `0x0009` | IMAGE_CRC_ERROR | 槽内 BIN 整体 CRC 不符 |
| `0x000A` | UNKNOWN_CMD | 当前处理器不支持该命令 |
| `0x000B` | VERSION_ERROR | 固件版本不符合策略 |

字节流接收器可能在形成完整帧之前就丢弃非法长度或前导字节，因此并非所有畸形输入都会收到 NACK。

## 8. 重传与幂等边界

Qt 采用逐帧等待应答，超时重发保存的原始帧。当前超时为 START 8000 ms、DATA 3000 ms、END 5000 ms，最大重试次数为 3。配置与发送逻辑见 [mainwindow.cpp](../QT_IAP/mainwindow.cpp)。

- **重复 START**：只在尚未接收首包等条件满足时允许重复应答；发送端必须保持原 START 内容不变，不能用重传改变会话参数。
- **重复 DATA**：对上一个已成功接收的序号再次 ACK，不重复推进或写入。该机制基于序号，发送端必须重发相同内容。
- **重复 END**：READY 状态且总包数匹配时可再次 ACK；设备复位后，原会话的幂等窗口结束。

START 的重复请求匹配条件在 APP 与 Bootloader 中并非完全相同；上位机应始终原帧重发，不依赖差异行为。

## 9. TCP 字节流与断线

接收器搜索 `AA 55`，收齐前 6 字节后解析 TOTAL_LEN，再累计到整帧长度。上层循环处理字节流，支持一帧分多次到达和多帧连续到达；TCP 单次接收长度不是协议帧边界。

接收中断后释放连接并清理未完成升级上下文。重连后重新发送 START，并重新擦除和传输候选镜像；当前不支持断点续传。可靠 active 镜像不作为此次接收的写入目标。

测试观察点与尚待归档的截图、日志见 [验证文档](validation.md)。
