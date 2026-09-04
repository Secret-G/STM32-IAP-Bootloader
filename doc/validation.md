# IAP 验证记录与证据归档

[返回项目主页](../README.md) · [协议详解](protocol.md)

## 1. 记录范围

下表继承原 README 对第一版已完成流程验证的记录。本次文档整理核对了相关实现，未重新执行板上测试；仓库中尚未归档对应运行截图和原始串口日志，因此这些条目是既有验证记录，不是本次新增测试报告。

| 场景 | 原 README 记录 | 后续归档应包含的观察点 |
| --- | --- | --- |
| 网络基础 | 已验证 | Ping、TCP 连接、双向收发及实际 IP / 端口 |
| 帧接收 | 已验证 | 拆包、粘包、半包、连续帧、异常前导字节的输入与应答 |
| TCP 完整 BIN 升级 | 已验证 | START / DATA / END、长度与 CRC、目标槽、Pending、设备复位 |
| 自动安装 | 已验证 | Bootloader 安装结果及 Run 区启动 |
| Trial 成功 | 已验证 | APP 确认、复位、Bootloader 确认及 active 更新 |
| Trial 失败回滚 | 已验证 | 未确认复位、旧 active 恢复、旧 APP 运行 |
| TCP 中途断线 | 已验证 | 会话释放、Qt 进度清理、重新 START 并完成升级 |
| Qt 自动重连 | 已验证 | 复位后重连、连接持续观察结果 |
| UART 恢复升级 | 已验证 | Bootloader 串口接收、校验、安装与启动 |

## 2. 优先补齐的四组展示证据

Qt 主界面截图已归档并展示在 README 首页，画面为设备未连接、尚未选择固件的初始状态。其余三组文件名为待补充建议，尚未归档。

| 证据组 | 文件路径 / 建议文件名 | 画面 / 日志内容 |
| --- | --- | --- |
| Qt 主界面（已归档） | [qt-iap-main.png](images/qt-iap-main.png) | 初始界面：连接配置、固件设置、进度与日志区域；设备未连接 |
| TCP 升级完成 | `images/tcp-upgrade-complete.png` | BIN 信息、发送完成、设备复位与重连观察 |
| Trial / Rollback | `images/trial-rollback.png` | 确认成功与未确认回滚两次实验的关键日志，明确区分场景 |
| UART 恢复 | `images/uart-recovery.png` | 串口配置、升级过程、Bootloader 安装与启动结果 |

截图之外，建议分别保留 `logs/trial-confirm.txt`、`logs/trial-rollback.txt`、`logs/tcp-upgrade.txt` 和 `logs/uart-recovery.txt`，避免只留下截断日志。

### 源码中的日志观察标记

以下是源码定义的标记，**不是已采集的运行日志**。实际取证时保留标记前后的上下文：

| 标记 | 用途 |
| --- | --- |
| `APP_TRIAL_START` | 新 APP 开始试运行 |
| `APP_TRIAL_CONFIRM_OK` | APP 写入确认成功 |
| `BOOT_TRIAL_CONFIRM_OK` | Bootloader 接受试运行确认 |
| `BOOT_TRIAL_NOT_CONFIRMED` | 启动时发现试运行未确认 |
| `BOOT_ROLLBACK_OK` | 可靠旧镜像回滚完成 |
| `BOOT_TRIAL_NO_ROLLBACK_IMAGE` | 首次安装等情况下没有可靠回滚源 |
| `BOOT_TRIAL_ABORT_OK` | 无回滚源时放弃试运行候选 |

标记定义见 [APP Trial](../A-APP-1/Drivers/BSP/app_trial/app_trial.c) 和 [Bootloader](../Boot_Loader/Drivers/BSP/int_bootloader.c)。

## 3. 单次实验记录模板

```text
日期 / 操作者：
代码提交 / 构建工具链：
硬件与供电条件：
通道与连接参数：TCP IP:Port 或 UART 波特率
升级前可靠版本 / active_slot：
候选 BIN 名称 / 版本 / 大小 / CRC16：
实验步骤及故障注入方式（如有）：
预期结果：
实际结果：
升级后的 Run 版本 / active_slot / pending_slot：
截图和完整日志路径：
通过 / 失败 / 尚待确认：
```

Qt 当前以重连后的稳定在线观察显示完成，尚未查询设备运行版本和回滚结果。验证“新版本升级成功”时，还需结合设备启动日志或可识别的版本行为；仅凭 TCP 重新连通，无法排除回滚后旧版本重新上线。

## 4. 仍待补充的验证

- **首次安装失败**：无 active 时未确认，确认设备留在 Bootloader 等待恢复，随后通过 UART 恢复。
- **掉电注入**：分别覆盖候选擦写、Flag 更新、安装和回滚的关键阶段，记录恢复后的状态与镜像 CRC。
- **重传边界**：丢弃 ACK、重复 DATA / END，核对写入位置、计数及应答；区分设备复位前后的会话。
- **长期稳定性**：循环升级、网络抖动和反复断连，记录轮次、耗时与异常。
- **Trial 健康范围**：当前以运行时间和 IWDG 为基础，多任务及外设联合健康确认属于后续能力。

这些场景在取得实测记录前，不应标为全部通过。
