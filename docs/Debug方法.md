# A.1.3 Debug 方法

**文档编号：** SW_TPM_PFR  
**导出时间：** 2026-06-11 16:47:40

**调试方式：** 命令行 debug · 图形 debug（GDB + VS Code）

## 目录

- [1. VS Code 需要安装的插件](#1-vs-code-需要安装的插件)
  - [1.1 WSL 插件](#11-wsl-插件)
  - [1.2 Native Debug 插件](#12-native-debug-插件)
- [2. 创建 launch.json](#2-创建-launchjson)
- [3. 调试](#3-调试)
- [4. 疑问](#4-疑问)
  - [4.1 没办法进行单步调试，打软件断点之后，没有办法执行过去](#41-没办法进行单步调试打软件断点之后没有办法执行过去)

---

## 1. VS Code 需要安装的插件 {#1-vs-code-需要安装的插件}

### 1.1 WSL 插件 {#11-wsl-插件}

![WSL 插件](md文件图片/Debug方法_assets/image_001.png)

### 1.2 Native Debug 插件 {#12-native-debug-插件}

![Native Debug 插件](md文件图片/Debug方法_assets/image_002.png)

---

## 2. 创建 launch.json {#2-创建-launchjson}

[![launch.json 配置示例](md文件图片/Debug方法_assets/image_003.png)](http://10.10.20.12:8090/download/attachments/144937379/launch.json?api=v2&modificationDate=1772093154248&version=1)

> 点击图片可下载 `launch.json` 模板文件。

![launch.json 创建步骤](md文件图片/Debug方法_assets/image_004.png)

其中需要注意，根据自己工程修改的有：

- **target**：为 DebugServer 中显示的 `target remote` 地址

![target remote 配置](md文件图片/Debug方法_assets/image_005.png)

- **elf 文件地址**：WSL 中编译生成的 elf 文件路径

![elf 文件路径](md文件图片/Debug方法_assets/image_006.png)

- **gdb 工具链路径**：WSL 中编译工具链所在路径

![gdb 工具链路径](md文件图片/Debug方法_assets/image_007.png)

---

## 3. 调试 {#3-调试}

![调试界面 1](md文件图片/Debug方法_assets/image_008.png)

![调试界面 2](md文件图片/Debug方法_assets/image_009.png)

此时代码停在 `debug_test_func` 中，串口打印了 `hello world` 但没有打印 `aa`。

可以通过左边的 **Registers** 查看寄存器的值。

---

## 4. 疑问 {#4-疑问}

### 4.1 没办法进行单步调试，打软件断点之后，没有办法执行过去 {#41-没办法进行单步调试打软件断点之后没有办法执行过去}

（原文档此处无进一步说明，请结合 DebugServer 连接状态、`launch.json` 中 `target`/`executable`/`gdb` 路径及断点所在代码是否已烧录到设备中排查。）
