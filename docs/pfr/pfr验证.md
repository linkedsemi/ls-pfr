# PFR 验证流程

**文档编号：** SW_TPM_PFR  
**适用平台：** LS102x EVK · Intel PFR  
**验证工具：** CH347（I2C / SPI）· PFR 签名工具 · 串口 Shell

本文档描述 PFR 从未配置（Unprovisioned）到完成 Provision、校验、Recovery、OTA 更新及 SPI Filter 功能验证的完整步骤。

---

## 目录

- [1. 未配置阶段上电 Log](#1-未配置阶段上电-log)
- [2. 配置流程（Provision）](#2-配置流程provision)
  - [2.1 对 BMC / PCH 固件签名](#21-对-bmc--pch-固件签名)
    - [2.1.1 BMC 固件签名](#211-bmc-固件签名)
    - [2.1.2 PCH 固件签名](#212-pch-固件签名)
  - [2.2 方式一：CH347 I2C 下发配置](#22-方式一ch347-i2c-下发配置)
    - [2.2.1 硬件接线](#221-硬件接线)
    - [2.2.2 获取 Root Key Hash 与 Offset](#222-获取-root-key-hash-与-offset)
    - [2.2.3 一键配置](#223-一键配置)
  - [2.3 方式二：串口 Shell 一键配置](#23-方式二串口-shell-一键配置)
- [3. 复位与外部 Flash 校验](#3-复位与外部-flash-校验)
- [4. Recovery 流程测试](#4-recovery-流程测试)
  - [4.1 取消 SPI Flash 读写保护](#41-取消-spi-flash-读写保护)
  - [4.2 CH347 与 PFR SPI 接线](#42-ch347-与-pfr-spi-接线)
  - [4.3 破坏 BMC Flash](#43-破坏-bmc-flash)
  - [4.4 复位并观察 Recovery Log](#44-复位并观察-recovery-log)
- [5. OTA 更新验证](#5-ota-更新验证)
  - [5.1 获取当前 SVN 号](#51-获取当前-svn-号)
  - [5.2 生成更新胶囊](#52-生成更新胶囊)
  - [5.3 下载更新胶囊到 BMC 暂存区](#53-下载更新胶囊到-bmc-暂存区)
  - [5.4 发送更新意图](#54-发送更新意图)
  - [5.5 确认更新后的 SVN 号](#55-确认更新后的-svn-号)
- [6. SPI Filter 功能验证](#6-spi-filter-功能验证)
  - [6.1 BMC JSON 中的 Recovery 区保护](#61-bmc-json-中的-recovery-区保护)
  - [6.2 读 Flash 命令拦截验证](#62-读-flash-命令拦截验证)

---

## 1. 未配置阶段上电 Log {#1-未配置阶段上电-log}

首次上电且尚未 Provision 时，状态机会进入 `do_unprovisioned`。串口典型输出如下：

```text
[00:00:02.652,000] <inf> platform_monitor_bhs: [FP->PFR] Monitor PWN_BTN[gpio@4006f260 0] registered
[00:00:02.652,000] <inf> platform_monitor_bhs: [FP->PFR] PWR_BTN[gpio@4006f260 0] = 1
[00:00:02.652,000] <inf> platform_monitor_bhs: [PFR->BMC] PWR_BTN[gpio@4006f260 1] = 1
[00:00:02.652,000] <dbg> linkedsemi_state_machine: enter_tzero: End
[00:00:02.652,000] <dbg> linkedsemi_state_machine: do_unprovisioned: Start
[00:00:02.652,000] <dbg> linkedsemi_state_machine: do_unprovisioned: End
```

---

## 2. 配置流程（Provision） {#2-配置流程provision}

Provision 前需先完成 BMC / PCH 固件签名；下发配置时 **2.2 与 2.3 任选其一** 即可。

### 2.1 对 BMC / PCH 固件签名 {#21-对-bmc--pch-固件签名}

**工具地址：** [PFR 签名工具](http://10.10.20.8:8000/sw/solutions/pfr_tool)

对 BMC、PCH 镜像分别签名，生成「烧录固件」与「更新胶囊」两类产物。

#### 2.1.1 BMC 固件签名 {#211-bmc-固件签名}

![BMC 固件签名](../md文件图片/pfr验证_assets/bmc.png)

| 产物 | 说明 |
| --- | --- |
| `obmc-OBMC-bhs-xxx_key_2_svn_1-pfr-final.bin` | 最终烧录到 Flash 的 BMC 固件 |
| `obmc-OBMC-bhs-xxx_key_2_svn_1_update_capsule.bin` | BMC 更新胶囊 |

#### 2.1.2 PCH 固件签名 {#212-pch-固件签名}

![PCH 固件签名](../md文件图片/pfr验证_assets/pch.png)

| 产物 | 说明 |
| --- | --- |
| `plta_svn1_bkc1_production.bin` | 最终烧录到 Flash 的 PCH 固件 |
| `plta_svn1_bkc1_upgrade.bin` | PCH 更新胶囊 |

### 2.2 方式一：CH347 I2C 下发配置 {#22-方式一ch347-i2c-下发配置}

通过 CH347 I2C 控制面板完成 Provision，适合与文档中其他 I2C 操作保持一致。

#### 2.2.1 硬件接线 {#221-硬件接线}

CH347 的 I2C 接到 PFR 板的 **I2C5 / I2C6**。同一总线上为 **1 个 I2C 主机（CH347）+ 2 个 I2C 从机（PFR）**。

![CH347 I2C 接线](../md文件图片/pfr验证_assets/ch347_i2c.png)

![PFR I2C 接口](../md文件图片/pfr验证_assets/pfr_i2c.png)

#### 2.2.2 获取 Root Key Hash 与 Offset {#222-获取-root-key-hash-与-offset}

通过 JSON 配置文件及 BIN 文件，读取 Root Key 的 Hash 值，以及 PCH、BMC 在 Flash 中的 Offset。

![获取 Provision 参数](../md文件图片/pfr验证_assets/get_provision.png)

#### 2.2.3 一键配置 {#223-一键配置}

点击 **一键配置**，将 Root Key Hash、PCH Offset、BMC Offset 下发至 PFR。

![一键配置](../md文件图片/pfr验证_assets/一键配置.png)

### 2.3 方式二：串口 Shell 一键配置 {#23-方式二串口-shell-一键配置}

无需 CH347 I2C 面板，直接在串口执行 Shell 命令，效果等价于 2.2.3 的一键配置。

**Shell 命令：**

```text
test ufm setProvisionData
```

**实现位置：**

| 项 | 路径 / 符号 |
| --- | --- |
| 源文件 | `pfr_tpm_development/applications/pfr_app/src/testShell/test_shell.c` |
| 处理函数 | `cmd_ufm_set_provision_data()` |

命令内部已写入默认 **Root Key Hash** 及 **BMC / PCH Offset**，执行后会完成 Provision 并锁定 UFM。

**相关 Shell 子命令：**

| 命令 | 说明 |
| --- | --- |
| `test ufm read <ITEM\|list>` | 读取 UFM 中指定 Provision 项 |
| `test ufm erase` | 擦除 Provision 数据（重新配置前使用） |
| `test ufm setProvisionData` | 一键写入 Root Key + Offset 并锁定 UFM |

**串口执行示例：**

![串口一键 Provision](../md文件图片/pfr验证_assets/uart_setProvision.png)

---

## 3. 复位与外部 Flash 校验 {#3-复位与外部-flash-校验}

Provision 完成后复位，PFR 对外部 Flash 进行校验。Log 中应能看到 **BMC / PCH 活跃分区与备份分区均校验通过**。

![校验通过 Log](../md文件图片/pfr验证_assets/verify.png)

---

## 4. Recovery 流程测试 {#4-recovery-流程测试}

### 4.1 取消 SPI Flash 读写保护 {#41-取消-spi-flash-读写保护}

通过串口 Shell 命令，临时取消 SPI Filter 对 Flash 的地址读写保护（便于后续用 CH347 直接写 Flash）。

![取消 Flash 读写保护](../md文件图片/pfr验证_assets/取消flash读写保护.png)

### 4.2 CH347 与 PFR SPI 接线 {#42-ch347-与-pfr-spi-接线}

![CH347 SPI 接线](../md文件图片/pfr验证_assets/ch347_spi.png)

![PFR SPI 接口](../md文件图片/pfr验证_assets/pfr_spi.png)

| 信号 | 连接说明 |
| --- | --- |
| MOSI | SPIM1、SPIM3 的 MON_IN MOSI |
| MISO | SPIM1、SPIM3 的 MON_IN MISO |
| SCK | SPIM1、SPIM3 的 MON_IN SCK |
| SCS0 | SPIM1 的 MON_IN CS |
| SCS1 | SPIM3 的 MON_IN CS |
| GND | 板上任意 GND |
| 3V3 | 可不接 |

### 4.3 破坏 BMC Flash {#43-破坏-bmc-flash}

通过 CH347 的 SPI 功能，对 BMC 对应 Flash 区域写入错误数据，模拟固件损坏。

![破坏 BMC Flash](../md文件图片/pfr验证_assets/破坏bmc的flash.png)

### 4.4 复位并观察 Recovery Log {#44-复位并观察-recovery-log}

复位后观察 PFR 串口 Log，预期流程如下：

1. BMC **Active 区校验失败**
2. 状态机进入 **`do_recovery`**
3. Recovery 完成后，BMC **Active 区校验通过**

![Recovery 过程 Log](../md文件图片/pfr验证_assets/recovery.png)

---

## 5. OTA 更新验证 {#5-ota-更新验证}

### 5.1 获取当前 SVN 号 {#51-获取当前-svn-号}

通过 I2C 控制面板读取当前 SVN 号，作为更新前基线。

![获取当前 SVN 号](../md文件图片/pfr验证_assets/获取当前svn号.png)

### 5.2 生成更新胶囊 {#52-生成更新胶囊}

使用 PFR 签名工具生成 **SVN 2** 的更新胶囊（版本号需高于当前 SVN）。

![生成 SVN2 更新胶囊](../md文件图片/pfr验证_assets/生成svn2的更新胶囊.png)

### 5.3 下载更新胶囊到 BMC 暂存区 {#53-下载更新胶囊到-bmc-暂存区}

通过 CH347 SPI，将更新胶囊写入 BMC Flash 对应的 **Staging 暂存区**。

![下载更新胶囊到 BMC 暂存区](../md文件图片/pfr验证_assets/下载更新胶囊到bmc暂存区.png)

### 5.4 发送更新意图 {#54-发送更新意图}

通过 I2C 控制面板发送 **Update Intent**，触发 PFR 执行更新流程。

![发送更新意图](../md文件图片/pfr验证_assets/发送更新意图.png)

### 5.5 确认更新后的 SVN 号 {#55-确认更新后的-svn-号}

更新完成后，再次通过 I2C 面板读取 SVN 号，确认已变为目标版本（如 SVN 2）。

![获取更新后的 SVN 号](../md文件图片/pfr验证_assets/获取更新后的svn号.png)

---

## 6. SPI Filter 功能验证 {#6-spi-filter-功能验证}

Provision 完成且 PFM 规则生效后，可通过 SPI Monitor 验证 **SPI Filter 是否正确拦截非法访问**。本节以 BMC Recovery 区为例。

### 6.1 BMC JSON 中的 Recovery 区保护 {#61-bmc-json-中的-recovery-区保护}

BMC 的 PFM JSON 配置中，**Recovery 区**（Flash 地址 `0x44000` 起）被定义为 **禁止 BMC SPI 读写** 的区域。PFR 应用该规则后，BMC 侧对该地址的访问应被 SPI Filter 拦截。

![BMC JSON Recovery 区定义](../md文件图片/pfr验证_assets/bmc_json定义.png)

### 6.2 读 Flash 命令拦截验证 {#62-读-flash-命令拦截验证}

通过 CH347 或 BMC 侧 SPI 发送 **读 Flash 命令**（目标地址落在 Recovery 保护区），观察 PFR 串口 Log 或 SPI Monitor 面板：应出现 **命令/地址被拦截（block）** 的记录，说明 SPI Filter 工作正常。

![SPI Filter 拦截验证](../md文件图片/pfr验证_assets/测试spi_filter.png)
