# A.1.2 Zephyr环境搭建

**文档编号：** SW_TPM_PFR  
**导出时间：** 2026-06-11 16:41:07

**操作系统：** WSL + Ubuntu · Python venv · 玄铁工具链 · Debug Server

## 目录

- [1. 准备工作](#1-准备工作)
  - [1.1 需要准备的软件和工具](#11-需要准备的软件和工具)
  - [1.2 硬件相关资源](#12-硬件相关资源)
    - [1.2.1 接线示意图](#121-接线示意图)
- [2. 开发环境搭建](#2-开发环境搭建)
  - [2.1 VS Code 安装](#21-vs-code-安装)
  - [2.2 WSL 安装及设置](#22-wsl-安装及设置)
    - [2.2.1 安装步骤以 Windows 官方最新资料为准](#221-安装步骤以-windows-官方最新资料为准)
    - [2.2.2 WSL 安装 Ubuntu 参考步骤](#222-wsl-安装-ubuntu-参考步骤)
  - [2.3 Zephyr 开发环境配置](#23-zephyr-开发环境配置)
    - [2.3.1 配置 GCC 工具链](#231-配置-gcc-工具链)
      - [2.3.1.1 环境变量配置](#2311-环境变量配置)
    - [2.3.2 Linkedsmei Zephyr 环境搭建](#232-linkedsmei-zephyr-环境搭建)
- [3. 固件编译烧录](#3-固件编译烧录)
  - [3.1 编译生成的固件所在位置](#31-编译生成的固件所在位置)
  - [3.2 安装 DebugServer](#32-安装-debugserver)
  - [3.3 安装烧录上位机](#33-安装烧录上位机)
  - [3.4 LOG 查看](#34-log-查看)

---

## 1. 准备工作 {#1-准备工作}

### 1.1 需要准备的软件和工具 {#11-需要准备的软件和工具}

需要安装的内容列表：

| # | 软件 | 类型 | 用途 |
| --- | --- | --- | --- |
| 1 | [Visual Studio Code](https://code.visualstudio.com/) | IDE | 代码文本编辑器，并且通过安装插件的方式为其他开发调试工具提供可视化界面 |
| 2 | [玄铁GCC编译器](https://github.com/linkedsemi/xuantie-900-gcc-elf-newlib-x86_64-v3.0.1) | GCC 编译器 | 编译器 |
| 3 | [玄铁DebugServer](https://www.xrvm.cn/community/download?versionId=4453644425750450176) | XuanTie DebugServer | 调试代理软件 |
| 4 | [FlashProgrammer](https://www.xrvm.cn/community/download?versionId=4425633167990394880) | 固件烧录上位机软件 | 固件烧录上位机 |
| 5 | [LinkedSemi Zephyr Project](https://github.com/linkedsemi/linkedsemi_zephyr_project) | SDK | SDK 工程文件 |

### 1.2 硬件相关资源 {#12-硬件相关资源}

| # | 内容 | 说明 |
| --- | --- | --- |
| 1 | LS102x EVK | <img src="md_pic/Zephyr_env_assets/image_001.png" width = "70%"/> |
| 2 | CKLINK 调试工具 | <img src="md_pic/Zephyr_env_assets/image_002.png" width = "70%"/> |
| 3 | 12V DC 电源 | <img src="md_pic/Zephyr_env_assets/image_003.png" width = "30%"/> |
| 4 | Type-C 线 | 用于连接电脑主机和 EVK，查看串口 Log 信息 |

#### 1.2.1 接线示意图 {#121-接线示意图}

<p align="center">
  <img src="md_pic/Zephyr_env_assets/image_004.png" width="70%"/>
</p>

---

## 2. 开发环境搭建 {#2-开发环境搭建}

### 2.1 VS Code 安装 {#21-vs-code-安装}

在 VS Code [官网](https://code.visualstudio.com/) 下载安装包，安装 IDE 工具。

### 2.2 WSL 安装及设置 {#22-wsl-安装及设置}

#### 2.2.1 安装步骤以 Windows 官方最新资料为准 {#221-安装步骤以-windows-官方最新资料为准}

- [如何使用 WSL 在 Windows 上安装 Linux](https://learn.microsoft.com/zh-cn/windows/wsl/install)
- [设置 WSL 开发环境](https://learn.microsoft.com/zh-cn/windows/wsl/setup/environment)

#### 2.2.2 WSL 安装 Ubuntu 参考步骤 {#222-wsl-安装-ubuntu-参考步骤}

<img src="md_pic/Zephyr_env_assets/image_005.png" width = "70%"/>

### 2.3 Zephyr 开发环境配置 {#23-zephyr-开发环境配置}

#### 2.3.1 配置 GCC 工具链 {#231-配置-gcc-工具链}

- 工具链下载地址：[玄铁GCC编译器](https://github.com/linkedsemi/xuantie-900-gcc-elf-newlib-x86_64-v3.0.1)

##### 2.3.1.1 环境变量配置 {#2311-环境变量配置}

`git clone` 仓库（**注意是 zephyr 分支**）之后，配置相关环境变量：

```bash
git clone -b zephyr https://github.com/linkedsemi/xuantie-900-gcc-elf-newlib-x86_64-v3.0.1.git
```

以下示例是将 gcc clone 到 `~/toolchains/` 目录之后配置环境变量：

```bash
export CROSS_COMPILE=~/toolchains/xuantie-900-gcc-elf-newlib-x86_64-v3.0.1/bin/riscv64-unknown-elf-
export ZEPHYR_TOOLCHAIN_VARIANT=cross-compile
export PATH=$PATH:~/toolchains/xuantie-900-gcc-elf-newlib-x86_64-v3.0.1/bin
```

#### 2.3.2 Linkedsmei Zephyr 环境搭建 {#232-linkedsmei-zephyr-环境搭建}

- 参考官方环境搭建说明：[Zephyr Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)

Linkedsemi Zephyr 开发环境参考步骤：

```bash
# 1. Update OS
sudo apt update && sudo apt upgrade

# 2. Install required dependencies
sudo apt install --no-install-recommends git cmake ninja-build gperf \
  ccache dfu-util device-tree-compiler wget python3-dev python3-venv python3-tk \
  xz-utils file make gcc gcc-multilib g++-multilib libsdl2-dev libmagic1

# 3. Verify versions
cmake --version
python3 --version
dtc --version

# 4. Create and activate Zephyr virtual environment
mkdir -p ~/venv
python3 -m venv ~/venv/zephyr_env
source ~/venv/zephyr_env/bin/activate

# 5. install West
pip install west
cd zephyr_work

# 6. clone linkedsemi zephyr project
git clone http://10.10.20.8:8000/sw/solutions/pfr_tpm_development.git

# 7. Get project source code
west init -l pfr_tpm_development
west update

# 8. Install Python dependencies
pip3 install -r zephyr/scripts/requirements.txt

# 9. try to build pfr_app
cd ~/zephyr_work
west build -p auto -b lsqsh_evb@1os/lsqsh/cpu1 pfr_tpm_development/applications/pfr_app
```

---

## 3. 固件编译烧录 {#3-固件编译烧录}

### 3.1 编译生成的固件所在位置 {#31-编译生成的固件所在位置}

上述命令编译之后，生成的固件在 `zephyr_work/build/zephyr` 目录下。

以编译 `linkedsemi_zephyr_project/pfr_tpm_development/pfr_app` 例程为例，输入下面命令编译：

```bash
west build -p auto -b lsqsh_evb@1os/lsqsh/cpu1 pfr_tpm_development/applications/pfr_app
```

编译生成的固件路径如下，烧录其中的 `zephyr_flash_lsqsh_evb_1os_lsqsh_cpu1.bin`：

```
└── zephyr_work
    ├── build
    │   ├── ...
    │   ├── zephyr
    │   │   ├── ...
    │   │   ├── zephyr.bin
    │   │   ├── zephyr_flash_bram_lsqsh_evb_1os_lsqsh_cpu1.bin
    │   │   ├── zephyr_flash_lsqsh_evb_1os_lsqsh_cpu1.bin
    │   │   ├── ...
    │   ├── ...
    ├── modules
    │   ├── ...
    ├── pfr_tpm_development
    │   ├── ...
    └── zephyr
        └── ...
```

### 3.2 安装 DebugServer {#32-安装-debugserver}

官方下载地址：[玄铁DebugServer](https://www.xrvm.cn/community/download?versionId=4453644425750450176)

安装完毕，接上 CKLINK 之后，会看到类似下面的 Log：

<img src="md_pic/Zephyr_env_assets/image_006.png" width = "70%"/>

### 3.3 安装烧录上位机 {#33-安装烧录上位机}

官方下载地址：[FlashProgrammer](https://www.xrvm.cn/community/download?versionId=4425633167990394880)

> ADD bin 格式烧录，勾选 Program 和 Verify，Address 填写：`0x8000000`

<img src="md_pic/Zephyr_env_assets/image_007.png" width = "70%"/>

- 注意 Flash 下载算法路径：`~/zephyr_work/modules/hal/linkedsemi/tools/prog/t-head/qsh_flash_algo.elf`

<img src="md_pic/Zephyr_env_assets/image_008.png" width = "70%"/>

**点击 Start 完成烧录**

### 3.4 LOG 查看 {#34-log-查看}

SDK 默认串口 LOG：

- 波特率：115200
- 注意串口选择：`COMxx USB-Enhanced-SERIAL-B CH342`

上述编译的固件烧录之后，会打印下面的信息：

<img src="md_pic/Zephyr_env_assets/image_009.png" width = "70%"/>
