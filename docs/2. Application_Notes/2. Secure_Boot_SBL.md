# SBL（boot 工程）说明

本文档对应工程：`pfr_tpm_development/applications/pfr_app/boot`  
核心实现：`boot_ram.c`、`boot.h`、`boot_port.h`、`SConstruct`

---

## 1. SBL 的作用

SBL（Secondary Bootloader）在芯片上电后、PFR 应用（Zephyr `pfr_app`）运行之前执行，主要职责：

| 序号 | 职责 | 对应函数 |
|------|------|----------|
| 1 | 初始化时钟、QSPI Flash、OTP、OTBN/哈希、SM4、日志等 | `platform_init()` |
| 2 | 使能 Flash 连续读与 Cache（为后续读镜像做准备） | `boot_flash_start_xip()` |
| 3 | 根据 `MODE_PIN_SECURE` 决定是否走安全启动 | `boot_io_read(MODE_PIN_SECURE)` |
| 4 | 安全模式下校验 A/B 槽镜像并必要时自愈 | `boot_flow()` → `boot_verify_flow()` / `boot_flow_recovery()` |
| 5 | 将选定槽位的 payload 拷贝到 SRAM 并跳转执行 | `boot_nonsecure()` → `goto_next()` |

A/B 槽与 DTS 分区对应关系见 [分区.md](./分区.md)：

- **A 槽**：`IMAGE_A_OFFSET = 0x20000`（`active`）
- **B 槽**：`IMAGE_B_OFFSET = 0x80000`（`recovery`）

---

## 2. 镜像头（校验对象）

结构体 `imageHeader_t`（`boot.h`），总长 **0x100** 字节。SBL 校验时关心的字段：

| 字段 | 用途 |
|------|------|
| `test_word[0/1]` | 魔数 `0xA5A53C3C`、`0x5A5AC3C3` |
| `offset` | payload 相对分区起点的偏移（打包时一般为 `0x100`） |
| `length` | payload 字节数 |
| `public_key_id` | OTP 中公钥表索引 |
| `hash_algo_id` | 摘要算法：SM3 / SHA256 / SHA384 |
| `sign[0x60]` | 签名 |
| `header_crc` | 头前 `0xFC` 字节的 CRC32 |
| `exe_addr` | 应用链接地址（须落在 SRAM，见下文加载说明） |

**摘要对齐范围**（`sign_verify`）：从 Flash 地址 **`分区 offset + 0x100`** 起，连续 **`length`** 字节（与 `header.offset` 字段一致时即为 `offset + header.offset`）。

---

## 3. 安全模式：单槽镜像校验流程

当 `MODE_PIN_SECURE = 1` 时，对每个候选槽位调用 `boot_verify_flow(flash_offset)`。  
函数内部顺序固定，任一步失败即返回 `false`，该槽视为无效。

**代码路径**：`boot_verify_flow()` → `sign_verify()` → `hash_calc()` / `boot_ecc_verify()`

### 3.1 文字说明（按执行顺序）

1. **读头**：从 `flash_offset` 读取 `sizeof(imageHeader_t)`。
2. **魔数**：`test_word[0/1]` 必须等于 `TEST_WORD0` / `TEST_WORD1`。
3. **头 CRC**：对 header 除最后 4 字节（`header_crc` 自身）计算 CRC32，与 `header_crc` 比较。
4. **取公钥**：根据 `public_key_id` 查 OTP 密钥头，从 `OTP_OFFSET_KEY_START` 读出公钥（最多 0x60 字节）。
5. **算摘要**：按 `hash_algo_id` 对 payload 做 SM3 / SHA256 / SHA384（分块读 Flash，缓冲区 `TEMP_BUF_SIZE`）。
6. **验签**：按 OTP 中密钥类型选择曲线（P256 / P384 / SM2），用 `boot_ecc_verify()` 校验 `sign[]` 与摘要是否匹配。
7. **返回**：全部通过则 `true`，否则 `false`。

### 3.2 校验流程图（单槽，一条主线）

```mermaid
flowchart TD
    S([boot_verify_flow]) --> R[读取 imageHeader_t]
    R --> W{test_word 合法?}
    W -->|否| F([槽位无效 false])
    W -->|是| C[CRC32 头 0xFC 字节]
    C --> Ck{与 header_crc 一致?}
    Ck -->|否| F
    Ck -->|是| K[OTP: public_key_id → 读公钥]
    K --> H[hash_algo_id: 对 offset+0x100 起 length 字节算摘要]
    H --> T{OTP 密钥类型}
    T -->|P384| V1[ECDSA P384 验签]
    T -->|SM2| V2[SM2 验签]
    T -->|P256| V3[ECDSA P256 验签]
    T -->|其它| F
    V1 --> Vk{签名匹配?}
    V2 --> Vk
    V3 --> Vk
    Vk -->|否| F
    Vk -->|是| OK([槽位有效 true])
```

---

## 4. 安全模式：A/B 选择与恢复流程

`boot_flow(secure_mode=true)` 在**同一次启动**内依次处理 A、B 两槽，逻辑如下（与 `boot_ram.c` 一致）：

1. `image_a_valid = boot_verify_flow(0x20000)`
2. `image_b_valid = boot_verify_flow(0x80000)`
3. 若 **仅 A 有效**：`boot_flow_recovery(A→B)`，再 `boot_verify_flow(B)` 更新 B 有效性
4. 若 **仅 B 有效**：`boot_flow_recovery(B→A)`，再 `boot_verify_flow(A)` 更新 A 有效性
5. 选启动槽：**A 有效优先 A**，否则 **B 有效用 B**，否则 **喂狗死循环**（不跳转应用）
6. 对选定槽调用 `boot_nonsecure()` → `goto_next()`

`boot_flow_recovery(src, dst)` 步骤：

1. 从 `src` 读 header  
2. 擦除 `dst` 的 header 区及 payload 区（按扇区对齐）  
3. 写入 header，再按 **256 字节**分页从 `src` 拷贝 payload 到 `dst`  

### 4.1 A/B 与恢复流程图（一条主线）

```mermaid
flowchart TD
    Start([boot_flow 安全模式]) --> VA[校验 A 槽 0x20000]
    VA --> VB[校验 B 槽 0x80000]
    VB --> D{仅 A 有效?}
    D -->|是| R1[recovery：A 拷到 B]
    R1 --> VB2[复校验 B 槽]
    VB2 --> Sel
    D -->|否| D2{仅 B 有效?}
    D2 -->|是| R2[recovery：B 拷到 A]
    R2 --> VA2[复校验 A 槽]
    VA2 --> Sel
    D2 -->|否| Sel{选启动槽}
    Sel -->|A 仍有效| UseA[offset = 0x20000]
    Sel -->|A 无效且 B 有效| UseB[offset = 0x80000]
    Sel -->|A、B 均无效| Hang[挂起：喂狗，不启动应用]
    UseA --> Load[boot_nonsecure: 头 CRC + payload 拷入 exe_addr]
    UseB --> Load
    Load --> Jump[goto_next 跳转应用]
```

> **说明**：A、B **同时有效**时不会触发 recovery，直接 **优先 A 槽** 启动。

---

## 5. 加载与跳转（当前实现：拷贝到 SRAM）

当前工程**不使用** Flash XIP 直跑应用的分支；打包时 `exe_addr` 应配置为 **SRAM 中的链接地址**（`pfr_boot_header_add_secure.py` 默认 `0x10124000`），使 `boot_nonsecure()` 走 **拷贝到 RAM** 路径：

1. 再次读取 header，校验 `header_crc`
2. 检查 `header.length` 不超过可用 SRAM（`__next_ram_size`）
3. `boot_flash_read(offset + header.offset, header.exe_addr, header.length)`
4. `goto_next(exe_addr)` 跳转到应用入口

`boot_ram.c` 中虽保留 `SRAM1_ADDR > exe_addr` 的分支，**当前产品流程不启用 XIP 启动**，文档不再展开该路径。

---

## 6. 非安全模式

`MODE_PIN_SECURE = 0` 时，`boot_flow` **跳过** A/B 签名校验与 `boot_flow_recovery`，默认从 A 槽偏移尝试 `boot_nonsecure()`（仍会做 header CRC）。  
量产环境建议固定为安全模式，并与 OTP 公钥、打包脚本配置一致。

---

## 7. SBL 固件编译与烧录镜像生成

工程通过 `boot/SConstruct` 调用 SDK 的 `image_build` 生成 `boot_ram`，并在链接后自动执行一串 **PostAction**，产出可烧录的带头镜像。

### 7.1 编译与链接

| 步骤 | 命令/动作 | 产出 |
|------|-----------|------|
| 1 | `scons`（在 `boot/` 目录） | 链接 `boot_ram.elf`（脚本 `bram.ld`，运行于 BRAM） |
| 2 | `objcopy -O binary` | `boot_ram.bin`（纯 payload，无安全头） |

主要源文件：`boot_ram.c`、`reset_handler.c`、`crypt_mbedtls.c` 及 OTBN/mbedtls 依赖。

### 7.2 安全头封装（`pfr_boot_header_add_secure.py`）

| 步骤 | 命令 | 说明 |
|------|------|------|
| 3 | `python pfr_boot_header_add_secure.py boot_ram.bin boot_ram_header.bin` | 在 bin 前拼接安全头 |

脚本默认行为（与 SBL 验签匹配时需与 OTP 一致）：

- `offset = 0x100`，`version = 0x1`
- **SM4-CTR 加密** payload（`do_crypt = True`，`decrypt_key_id = 4`）
- **SM2 签名** payload（`do_sign = True`，`public_key_id = 6`）
- `exe_addr = 0x10124000`（SRAM 执行地址）
- 头尾写入 `header_crc`

输出布局：`[ imageHeader 区 ][ 加密后的 boot_ram.bin ]`

### 7.3 辅助产物

| 步骤 | 产出 | 用途 |
|------|------|------|
| 4 | `header_show.py boot_ram_header.bin` | 解析并打印头字段，便于核对 |
| 5 | `objdump` / `readelf` | `boot_ram.asm`、`boot_ram.defsym` 调试 |
| 6 | `objcopy -O ihex` | `boot_ram.hex` |

### 7.4 合并烧录镜像（`bin_merge.py`）

| 步骤 | 命令 | 说明 |
|------|------|------|
| 7 | `bin_merge.py -i boot_ram_header.bin -a 0x0 -i2 boot_ram_header.bin -a2 0x10000 -o boot_ram_header_double.bin` | 将**同一份**带头镜像放入两个 Flash 偏移 |

合并规则：

- 输出缓冲区按最大结束地址分配，**未填充区域为 0xFF**
- 第一份放在 **0x00000**（常用于 BRAM/启动链或低地址备份）
- 第二份放在 **0x10000**（与部分板级双副本/备份布局一致）
- 最终复制到 `boot/bin/` 目录：`boot_ram_header.bin`、`boot_ram_header_double.bin`

### 7.5 烧录镜像生成流程图

```mermaid
flowchart LR
    subgraph build [编译链接]
        A1[boot_ram.c 等源文件] --> A2[SCons image_build]
        A2 --> A3[boot_ram.elf]
        A3 --> A4[boot_ram.bin]
    end
    subgraph pack [安全头封装]
        A4 --> B1[pfr_boot_header_add_secure.py]
        B1 --> B2[SM4 加密 payload]
        B2 --> B3[SM2 签名]
        B3 --> B4[boot_ram_header.bin]
    end
    subgraph merge [合并与归档]
        B4 --> C1[header_show 校验打印]
        B4 --> C2[bin_merge 0x0 + 0x10000]
        C2 --> C3[boot_ram_header_double.bin]
        B4 --> C4[复制到 boot/bin/]
        C3 --> C4
    end
```

PFR 应用镜像请使用 **`pfr_app_header_add_secure.py`** 打包后烧录至 **A/B 分区**（`0x20000` / `0x80000`），头格式与 SBL 使用的 `imageHeader_t` 字段含义一致，但默认算法组合（如 P384 + SHA384）可与 Boot 脚本不同，以各自脚本参数为准。

---

## 8. 参考文件

| 文件 | 说明 |
|------|------|
| `boot/boot_ram.c` | 启动、校验、恢复、跳转 |
| `boot/boot.h` | `imageHeader_t`、算法枚举 |
| `boot/boot_port.h` | `MODE_PIN_SECURE`、BRAM 区大小 |
| `boot/SConstruct` | 编译与 PostAction 链 |
| `tools/pfr_boot_header_add_secure.py` | SBL 镜像带头打包 |
| `tools/bin_merge.py` | 多地址合并烧录文件 |
| `docs/pfr/分区.md` | ROT Flash 分区布局 |
