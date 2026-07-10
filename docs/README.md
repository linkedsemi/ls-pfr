# PFR 文档索引

本目录存放 **Intel PFR（Platform Firmware Resilience）** 相关开发与测试文档，按用途分为四层：

| 目录 | 用途 |
|------|------|
| [1. Getting_Start/](1.%20Getting_Start/) | 环境搭建、固件烧录、调试方法 |
| [2. Application_Notes/](2.%20Application_Notes/) | Intel PFR 机制与设计说明（运行时流程、分区、Provision/Verify/Update 等） |
| [3. Test_Guide/](3.%20Test_Guide/) | 端到端功能验证步骤 |
| [4. Platform_Notes/](4.%20Platform_Notes/) | 芯片平台与安全基础（Secure Boot、OTP、SPI/QSPI、I2C/SPI Filter 等） |

文档插图统一放在 [md_pic/](md_pic/) 下，Markdown 内以 `../md_pic/<子目录>/` 引用。

---

## 推荐阅读顺序

1. **Getting Start** — 搭好 Zephyr 环境并完成首次烧录、串口 Log 查看  
2. **Platform Notes** — 了解 Secure Boot、OTP、Flash 与外设 Filter 等芯片平台能力  
3. **Application Notes** — 按需查阅 Provision / Verify / Update 等 PFR 机制  
4. **Test Guide** — 按步骤完成签名、Provision、Recovery、Update、SPI Filter 验证  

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
| [2. Secure_Boot_SBL.md](2.%20Application_Notes/2.%20Secure_Boot_SBL.md) | PFR 工程 SBL（`boot/`）启动链路与镜像校验实现细节 |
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

## 4. Platform Notes

芯片平台与安全基础文档，面向 LS102x 终端客户与驱动集成；PFR 应用运行所依赖的启动链、密钥存储与外设能力均在此查阅。

| 文档 | 说明 |
|------|------|
| [1. SecureBoot流程说明.md](4.%20Platform_Notes/1.%20SecureBoot流程说明.md) | LS102x BootROM → SBL 安全启动链、A/B 分区切换与 DICE |
| [2. OTP应用说明.md](4.%20Platform_Notes/2.%20OTP应用说明.md) | OTP 布局、烧录要点及与 Secure Boot / DICE 的关系 |
| [3. SPI_Filter_Monitor_Master应用说明.md](4.%20Platform_Notes/3.%20SPI_Filter_Monitor_Master应用说明.md) | SPI Filter 驱动：Monitor / Filter / Master 模式与设备树配置 |
| [4. I2C_Filter_Monitor_Master应用说明.md](4.%20Platform_Notes/4.%20I2C_Filter_Monitor_Master应用说明.md) | I2C Filter 驱动：Monitor / Filter / Master 模式与设备树配置 |
| [5. SPI_QSPI 接口应用说明.md](4.%20Platform_Notes/5.%20SPI_QSPI%20接口应用说明.md) | 内部 / 外部 NOR Flash 控制器（SPI1–4、QSPI1/2）与访问方法 |

> **与 Application Notes 中 Secure Boot 文档的区别**：`Platform_Notes/1. SecureBoot流程说明.md` 描述芯片级 BootROM 安全启动机制；`Application_Notes/2. Secure_Boot_SBL.md` 对应 PFR 工程 `boot/` 目录下的 SBL 实现与镜像校验细节。

---

## 与代码的对应关系（简表）

| 主题 | 主要源码 |
|------|----------|
| 状态机 | `applications/pfr_app/src/LinkedsemiStateMachine/` |
| Intel PFR 逻辑 | `applications/pfr_app/src/intel_pfr/` |
| 板级分区 / Mailbox | `applications/pfr_app/boards/lsqsh_evb_cpu1*.overlay` |
| SBL | `applications/pfr_app/boot/` |
| SPI Filter | `modules/lib/zephyr_pfr_tpm/drivers/pfr/spi/` |
| I2C Filter | `modules/lib/zephyr_pfr_tpm/drivers/pfr/i2c/` |
| SPI/QSPI Flash | `spi_ls.c`、`spi_dw.c`、`qspi_ls.c`（见 Platform Notes §5） |
