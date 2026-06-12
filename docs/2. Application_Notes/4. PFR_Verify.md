# Intel PFR 固件校验说明

本文说明 `CONFIG_INTEL_PFR=y` 时，**镜像在 Flash 上如何组织**、**Block0 / Block1 各自校验什么**、以及 **结构体字段含义**。实现见 `intel_pfr_verification.c`、`intel_pfr_provision.c`、`intel_pfr_pfm_manifest.c`。

---

## 1. 校验在解决什么问题

Intel PFR 对 PFM / Update Capsule 等镜像采用 **“签名链 + 内容摘要”** 两层信任：


| 阶段                              | 目的                                            | 信任来源                                                                |
| ------------------------------- | --------------------------------------------- | ------------------------------------------------------------------- |
| **Block1**                      | 证明 **Block0 元数据** 未被篡改                        | Root Key（与 UFM 中 provision 的 root hash 一致）→ CSK → Block0 Entry 逐级验签 |
| **Block0**                      | 证明 **受保护内容（Protected Content, PC）** 与镜像中声明的一致 | 对 PC 区间重算 SHA256/SHA384，与 Block0 中 `Sha256Pc` / `Sha384Pc` 比较       |
| **PFM SPI Region**（活动 PFM 额外一步） | 证明 **PFM 中列出的各 Flash 区域** 与现场一致               | 按 PFM body 中 region 描述重算 hash，与 PFM 内保存的 hash 比较                    |


**镜像起始地址**：代码里用 `manifest->address` 表示当前待验镜像在对应 SPI Flash 上的 **起始绝对字节地址**（例如从 UFM 读出的 `BMC_ACTIVE_PFM_OFFSET`、`PCH_ACTIVE_PFM_OFFSET`）。下文凡写「镜像起始地址」，均指该字段。

---

## 2. Flash 上的布局与偏移

标准 ECDSA PFM 在镜像起始地址处排布 **1 KiB 签名块**（`PFM_SIG_BLOCK_SIZE = 0x400`），其后紧跟 PC。

```
绝对地址（相对镜像起始地址）    长度(典型)    内容
────────────────────────────────────────────────────────
+ 0x000                         128 B        Block0（PFR_AUTHENTICATION_BLOCK0）
+ 0x080                         484 B        Block1（Tag + Root + CSK + Block0Entry）
+ 0x400                         PcLength     Protected Content（PC，含 PFM 头等）
```

示例：若 `manifest->address = 0x02FF0000`（PCH Active PFM），则 Block0 位于 Flash `0x02FF0000`，Block1 位于 `0x02FF0080`，PC 位于 `0x02FF0400`。

### 2.1 Block1 内部偏移（相对 `manifest->address + 0x80`）

Block1 紧接 Block0 之后，起点为 **镜像起始地址 + 128 字节**（`sizeof(PFR_AUTHENTICATION_BLOCK0)`）。


| 相对 Block1 起点                | 相对镜像起始地址  | 字段               | 典型大小       |
| --------------------------- | --------- | ---------------- | ---------- |
| `0x00`                      | `+ 0x80`  | `TagBlock1`      | 4          |
| `0x04`                      | `+ 0x84`  | `ReservedBlock1` | 12         |
| `0x10`                      | `+ 0x90`  | `RootEntry`      | 132        |
| `0x94`（`CSK_START_ADDRESS`） | `+ 0x114` | `CskEntry`       | 232（ECDSA） |
| `0x94 + 232`                | `+ 0x1FC` | `Block0Entry`    | 104（ECDSA） |


宏 `CSK_START_ADDRESS = 148` 表示 **CSK 相对 Block1 起点** 的偏移（`16 + 132 = 148`）。

Block1 总长约 **484 字节**（`sizeof(PFR_AUTHENTICATION_BLOCK1)`），仍落在 1 KiB 签名块的前半段。

### 2.2 Protected Content（PC）起始地址

Block0 校验通过后，对 **PC** 做 hash 的起始地址与签名算法有关（均在 **镜像起始地址** 之上累加）：


| 算法族                         | PC 起始偏移    | 宏                              |
| --------------------------- | ---------- | ------------------------------ |
| ECDSA secp256r1 / secp384r1 | `+ 0x400`  | `PFM_SIG_BLOCK_SIZE`（1024）     |
| LMS                         | `+ 0x1400` | `LMS_PFM_SIG_BLOCK_SIZE`（5120） |
| RSA 3K 变体                   | `+ 0xC00`  | `PFM_SIG_BLOCK_SIZE_3K`（3072）  |


PC 长度 = Block0 中的 `PcLength`；hash 结果与 Block0 里的 `Sha256Pc` / `Sha384Pc` 比较。

---

## 3. 校验流程（核心顺序）

入口函数：`intel_pfr_manifest_verify()`（由活动/恢复/更新路径在设置好 `manifest->address` 后调用）。

```mermaid
flowchart TD
    S1[从 manifest->address+8 读取 PcType] --> S2{密钥吊销检查 validate_kc}
    S2 -->|失败| FAIL[校验失败]
    S2 -->|通过| S3[Block1 校验 intel_block1_verify]
    S3 --> S4[Root Entry 与 UFM root hash 比对]
    S4 --> S5{kc_flag == 0?}
    S5 -->|是| S6[CSK 验签 → Block0 Entry 验签]
    S5 -->|否| S7[仅用 Root 验 Block0 Entry]
    S6 --> S8[Block0 校验 intel_block0_verify]
    S7 --> S8
    S8 --> S9[对 PC 区间算 hash]
    S9 --> S10{与 Sha256Pc / Sha384Pc 一致?}
    S10 -->|否| FAIL
    S10 -->|是| S11[manifest 级校验通过]
    S11 --> S12{活动 PFM?}
    S12 -->|是| S13[pfm_spi_region_verification]
    S12 -->|否| DONE[结束]
    S13 --> DONE
```



活动镜像在 `pfr_active_verify()` 中还会在 manifest 校验成功后执行 **PFM SPI Region** 校验（上图中最后一步）。

---

## 4. Block1 与签名链

```c
typedef struct _PFR_AUTHENTICATION_BLOCK1 {
    uint32_t  TagBlock1;           // 0xF27F28D7 (BLOCK1TAG)
    uint8_t   ReservedBlock1[12];
    KEY_ENTRY RootEntry;           // 根公钥条目
    CSKENTRY  CskEntry;            // 代码签名密钥 + 对 CSK 的签名
    BLOCK0ENTRY Block0Entry;       // 对整块 Block0 的签名
} PFR_AUTHENTICATION_BLOCK1;
```

### 4.1 Root Entry（`KEY_ENTRY`）


| 字段                    | 含义                                                         |
| --------------------- | ---------------------------------------------------------- |
| `Tag`                 | `0xA757A046`（`BLOCK1_ROOTENTRY_TAG`）                       |
| `PubCurveMagic`       | 公钥曲线类型：`PUBLIC_SECP256_TAG` / `PUBLIC_SECP384_TAG` / LMS 等 |
| `KeyPermission`       | 权限位，Root 期望为 `0xFFFFFFFF`                                  |
| `KeyId`               | Root 期望为 `0xFFFFFFFF`                                      |
| `PubKeyX` / `PubKeyY` | ECDSA 公钥坐标（各 48 字节）                                        |
| `Reserved`            | 保留，须符合规范                                                   |


**校验目的**：`verify_root_key_entry()` 将 Root 公钥与 **UFM provision 区** 中烧录的 root key hash 比对，建立信任锚；并设置后续使用的 `manifest->hash_curve`（SHA256+secp256 或 SHA384+secp384 等）。

### 4.2 CSK Entry（`CSKENTRY`）


| 字段                                | 含义                                                |
| --------------------------------- | ------------------------------------------------- |
| `CskEntryInitial`                 | 内嵌 `KEY_ENTRY`，Tag 为 `0x14711C2F`（`BLOCK1CSKTAG`） |
| `CskSignatureMagic`               | 签名算法标签（如 `SIGNATURE_SECP256_TAG`）                 |
| `CskSignatureR` / `CskSignatureS` | 对 CSK 公钥材料的 ECDSA 签名                              |


**校验目的**（`kc_flag == 0` 时）：

1. 用 **Root 公钥** 对 `CskEntryInitial`（自 `PubCurveMagic` 起）的 hash 验 `CskSignature`。
2. 验签通过后，将 CSK 公钥装入 `manifest->verification->pubkey`，再验 **Block0 Entry**。

### 4.3 Block0 Entry（`BLOCK0ENTRY`）


| 字段                                      | 含义                                    |
| --------------------------------------- | ------------------------------------- |
| `TagBlock0Entry`                        | `0x15364367`（`BLOCK1_BLOCK0ENTRYTAG`） |
| `Block0SignatureMagic`                  | 签名算法                                  |
| `Block0SignatureR` / `Block0SignatureS` | 签名值                                   |


**校验目的**：对 **整块 128 字节的 Block0**（Flash 读起始 = `manifest->address`，长度 = `sizeof(PFR_AUTHENTICATION_BLOCK0)`）算 hash，用 **CSK 公钥**（或吊销场景下的 **Root 公钥**，`kc_flag != 0`）验证该签名。

### 4.4 Block1 子流程

```mermaid
flowchart TD
    B1[从 manifest->address+0x80 读 TagBlock1 与 RootEntry] --> B2{TagBlock1 == 0xF27F28D7?}
    B2 -->|否| FAIL[失败]
    B2 -->|是| B3[verify_root_key_entry Root 公钥 vs UFM hash]
    B3 --> B4{kc_flag}
    B4 -->|0| B5[从 manifest->address+0x114 读 CSK]
    B5 --> B6[Root 验 CSK 签名]
    B6 --> B7[CSK 验 Block0 Entry 签名 摘要对象=128 字节 Block0]
    B4 -->|非0| B8[Root 直接验 Block0 Entry]
    B7 --> OK[Block1 通过]
    B8 --> OK
```



---

## 5. Block0：结构、字段与校验

Block1 通过后，由 `intel_block0_verify()` 校验 Block0 本身及其声明的 PC 摘要。

### 5.1 结构体与 Flash 内偏移

Block0 从 **镜像起始地址**（`manifest->address`）起共 **128 字节**：

```c
typedef struct _PFR_AUTHENTICATION_BLOCK0 {
    uint32_t Block0Tag;      // 0xB6EAFD19
    uint32_t PcLength;       // PC 长度
    uint32_t PcType;         // 内容类型
    uint32_t Reserved1;
    uint8_t  Sha256Pc[32];
    uint8_t  Sha384Pc[48];
    uint8_t  Reserved2[32];  // 须为 0
} PFR_AUTHENTICATION_BLOCK0;
```


| 相对镜像起始地址 | 字段              | 说明                               |
| -------- | --------------- | -------------------------------- |
| `+ 0x00` | `Block0Tag`     | 魔数，须为 `0xB6EAFD19`（`BLOCK0TAG`）  |
| `+ 0x04` | `PcLength`      | PC 字节长度，须 ≥128 且为 128 的倍数        |
| `+ 0x08` | `PcType`        | 受保护内容类型，见下表                      |
| `+ 0x0C` | `Reserved1`     | 保留                               |
| `+ 0x10` | `Sha256Pc[32]`  | PC 的 SHA-256（secp256r1 / LMS256） |
| `+ 0x30` | `Sha384Pc[48]`  | PC 的 SHA-384（secp384r1 / LMS384） |
| `+ 0x60` | `Reserved2[32]` | 须全 0                             |


**校验目的（总述）**：Block1 已证明 Block0 元数据上的签名可信；Block0 校验再确认 **从 PC 起点起、长度为 `PcLength` 的固件数据** 与 Block0 内嵌的 `Sha256Pc` / `Sha384Pc` 一致。

### 5.2 PcType 常用值

（定义于 `intel_pfr_verification.h`）


| 值         | 含义                                                |
| --------- | ------------------------------------------------- |
| `0x00`    | CPLD 更新 Capsule                                   |
| `0x01`    | PCH PFM                                           |
| `0x02`    | PCH Update Capsule                                |
| `0x03`    | BMC PFM                                           |
| `0x04`    | BMC Update Capsule                                |
| `0x05`    | PCH Seamless Update Capsule                       |
| `0x06`    | AFM                                               |
| `0x100` 等 | Key Cancellation 吊销证书（`KEY_CANCELLATION_CAPSULE`） |
| `0x200`   | CPLD Decommission Capsule                         |


吊销/退役类 Capsule 的 `PcLength` 固定为 **128 字节**。

### 5.3 `intel_block0_verify()` 步骤

1. 从 Flash 地址 `**manifest->address`** 起读取 **128 字节**，解析为 `PFR_AUTHENTICATION_BLOCK0`，检查 `Block0Tag` 是否为 `0xB6EAFD19`。
2. 检查 `PcLength`：须 ≥128、为 128 的倍数；吊销/退役e Capsul 须为 128。
3. 检查 `Reserved2` 各字节均为 0。
4. 按 Block1 阶段确定的 `hash_curve` 选择 SHA-256 或 SHA-384；对 **§2.2** 中的 PC 区间（起始 = 镜像起始地址 + 签名块大小，长度 = `PcLength`）调用 `get_hash()`。
5. 将计算结果与 Block0 中的 `Sha256Pc` 或 `Sha384Pc` 做 `memcmp`。

入口前还会从 `**manifest->address + BLOCK0_PCTYPE_ADDRESS`**（即镜像起始地址 + 8）提前读取 `PcType`，用于密钥吊销检查（`validate_kc`）。

```mermaid
flowchart LR
    C1[Block0 已通过 Block1 签名] --> C2[读 PcLength / PcType]
    C2 --> C3[对 PC 区间计算 hash]
    C3 --> C4{摘要与 Sha256Pc 或 Sha384Pc 一致?}
    C4 -->|是| C5[Block0 通过]
    C4 -->|否| C6[失败]
```



---

## 6. PFM SPI Region 校验（活动镜像第二步）

在 `pfr_active_verify()` 中，`manifest->base->verify()`（内部即上述 Block1+Block0）成功后：

- `pfm_spi_region_verification()` 解析 PFM body 中的 **SPI region 描述**；
- 对每个带 `SHA256HashPresent` / `SHA384HashPresent` 的 region，从 Flash 读出对应区间重算 hash；
- 与 PFM 中记录的 region hash 比较。

**目的**：Block0 只保证“从 PC 起点起的一段连续数据”正确；PFM 进一步保证 **BMC/PCH Flash 上各固件槽位（如 fit-image）** 与 PFM 声明一致。

```mermaid
flowchart TD
    R1[manifest 校验已通过] --> R2[解析 PFM body]
    R2 --> R3[遍历 SPI region 条目]
    R3 --> R4[按条目地址与长度读 Flash]
    R4 --> R5[计算 hash]
    R5 --> R6{与 PFM 中 hash 一致?}
    R6 -->|全部通过| R7[活动 PFM 校验完成]
    R6 -->|任一失败| R8[失败]
```



---

## 7. 变体说明（3K RSA / LMS）

工程中还定义了更大结构体，偏移会变化：


| 变体                             | Block0 大小       | 签名块大小  | 备注                                   |
| ------------------------------ | --------------- | ------ | ------------------------------------ |
| 标准 ECDSA                       | 128 B           | 1024 B | 本文默认                                 |
| `PFR_AUTHENTICATION_BLOCK0_3K` | 更大（含 Sha512Pc）  | 3072 B | `PFM_SIG_BLOCK_SIZE_3K`              |
| LMS                            | 128 B Block0 类似 | 5120 B | 使用 `*_lms` 结构体与 `mbedtls_lms_verify` |


LMS 时 Block1 内 Root/CSK/Block0Entry 为变长布局，Block0 Entry 的 Flash 地址由运行时 `offset` 计算，逻辑与 ECDSA 相同：**Root → CSK → Block0 Entry → Block0 PC hash**。

---

## 8. 相关源码（按需阅读）


| 文件                           | 内容                                                                      |
| ---------------------------- | ----------------------------------------------------------------------- |
| `intel_pfr_verification.h`   | Block0/1 结构体、偏移宏、PcType 枚举                                              |
| `intel_pfr_verification.c`   | `intel_pfr_manifest_verify`、`intel_block1_verify`、`intel_block0_verify` |
| `intel_pfr_provision.c`      | `verify_root_key_entry`、UFM root hash                                   |
| `intel_pfr_authentication.c` | `pfr_active_verify`、活动/恢复入口                                             |
| `intel_pfr_pfm_manifest.c`   | `pfm_spi_region_verification`                                           |
| `intel_pfr_definitions.h`    | Tag 魔数、`PFM_SIG_BLOCK_SIZE` 等常量                                         |


---

## 9. 一句话归纳

```
镜像起始地址 manifest->address
  → Block1：UFM Root 信任链验证 Block0 元数据的签名
  → Block0：摘要验证 PC 固件内容
  →（活动 PFM）PFM region：逐区验证 Flash 上的实际固件
```

