# PFR 文档索引

本目录存放 **Intel PFR（Platform Firmware Resilience）** 相关开发与测试文档，按用途分为三层：

| 目录 | 用途 |
|------|------|
| [1. Getting_Start/](1.%20Getting_Start/) | 环境搭建、固件烧录、调试方法 |
| [2. Application_Notes/](2.%20Application_Notes/) | PFR 机制与设计说明（运行时流程、分区、安全启动等） |
| [3. Test_Guide/](3.%20Test_Guide/) | 端到端功能验证步骤 |

文档插图统一放在 [md_pic/](md_pic/) 下，Markdown 内以 `../md_pic/<子目录>/` 引用。

---

## 推荐阅读顺序

1. **Getting Start** — 搭好 Zephyr 环境并完成首次烧录、串口 Log 查看  
2. **Application Notes** — 按需查阅 Provision / Verify / Update 等机制  
3. **Test Guide** — 按步骤完成签名、Provision、Recovery、Update、SPI Filter 验证  

---

## 1. Getting Start

| 文档 | 说明 |
|------|------|
| [1. PFR_Zephyr环境搭建.md](1.%20Getting_Start/1.%20PFR_Zephyr环境搭建.md) | WSL、工具链、Linkedsemi Zephyr 工程克隆与 `pfr_app` 编译 |
| [2. 固件烧录.md](1.%20Getting_Start/2.%20固件烧录.md) | 命令行 / 图形界面上位机烧录 ROT Flash |
| [3. Debug方法.md](1.%20Getting_Start/3.%20Debug方法.md) | GDB + VS Code 图形调试与常见问题 |

---

## 2. Application Notes

| 文档 | 说明 |
|------|------|
| [1. PFR Flash Partions.md](2.%20Application_Notes/1.%20PFR%20Flash%20Partions.md) | ROT 内部 QSPI 分区布局、BMC/PCH 外部 Flash 映射与安全镜像头 |
| [2. Secure_Boot_SBL.md](2.%20Application_Notes/2.%20Secure_Boot_SBL.md) | SBL（boot 工程）启动链路与安全校验 |
| [3. PFR_Provision.md](2.%20Application_Notes/3.%20PFR_Provision.md) | BMC 经 SMBus Mailbox 完成 UFM Provision 的流程与寄存器 |
| [4. PFR_Verify.md](2.%20Application_Notes/4.%20PFR_Verify.md) | Block0 / Block1 校验、PFM 与镜像结构 |
| [5. PFR_Recovery.md](2.%20Application_Notes/5.%20PFR_Recovery.md) | Recovery 触发条件与 `recover_image()` 恢复策略 |
| [6. PFR_Update.md](2.%20Application_Notes/6.%20PFR_Update.md) | Update Intent、staging → active/recovery 更新流程 |
| [7. PFR_Seamless_Update.md](2.%20Application_Notes/7.%20PFR_Seamless_Update.md) | Seamless Update 状态机入口与 Update 阶段行为 |
| [8. Intel_PFR_PBC.md](2.%20Application_Notes/8.%20Intel_PFR_PBC.md) | Update Capsule 的 PBC 解压缩与 Active Flash 写入 |
| [9. PFR_CheckPoint.md](2.%20Application_Notes/9.%20PFR_CheckPoint.md) | Checkpoint 机制与 watchdog / recovery 关系 |

---

## 3. Test Guide

| 文档 | 说明 |
|------|------|
| [1. PFR 功能验证.md](3.%20Test_Guide/1.%20PFR%20功能验证.md) | BMC/PCH 固件签名；CH347 EVT I2C/SPI 接线；Provision、Verify、Recovery、Update、SPI Filter 实测步骤 |

---

## 与代码的对应关系（简表）

| 主题 | 主要源码 |
|------|----------|
| 状态机 | `applications/pfr_app/src/LinkedsemiStateMachine/` |
| Intel PFR 逻辑 | `applications/pfr_app/src/intel_pfr/` |
| 板级分区 / Mailbox | `applications/pfr_app/boards/lsqsh_evb_cpu1*.overlay` |
| SBL | `applications/pfr_app/boot/` |
