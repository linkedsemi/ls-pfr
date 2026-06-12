# Intel PFR PBC 解压缩说明

本文说明 `intel_pfr_pbc.c` 中 **`decompress_capsule()`** 如何把 staging / recovery 区里的 **Update Capsule** 展开写到 BMC 或 PCH 的 **Active Flash**，以及 **`PBC_HEADER`**、**`PFM_SPI_DEFINITION`** 在流程中的作用。

调用方：`intel_pfr_update.c`（更新 Active）、`intel_pfr_recovery.c`（recovery → active）。

---

## 1. 解压在整体流程中的位置

```mermaid
flowchart LR
    subgraph 输入
        S[Staging/Recovery 已验签 Capsule]
    end
    subgraph decompress_capsule
        P[解析 Capsule 内 PFM]
        L[遍历 PFM body 中 SPI 区域定义]
        D[按 PBC 位图解压到 Flash 各段]
        U[拷贝 Active PFM 元数据]
    end
    subgraph 输出
        F[BMC/PCH Active：固件与 Active PFM]
    end
    S --> P --> L --> D --> U --> F
```

Capsule 在更新/恢复前已通过 `pfr_staging_verify()` 等完成 **Block0/Block1 + PFM** 认证；解压阶段 **不再验签**，只按 PFM 描述和 PBC 位图写 Flash。

---

## 2. Capsule 在 Flash 上的布局

数据源地址：

- **更新**：`manifest->staging_address`（UFM 中 staging offset）
- **恢复**：`manifest->recovery_address`

标准 ECDSA 布局（`PFM_SIG_BLOCK_SIZE = 0x400`）示意：

```
镜像起始地址（staging 或 recovery）
├── [0 .. 0x3FF]     签名块（Block0 + Block1）
├── [0x400 ..]       Signed PFM 区
│   ├── PFM_STRUCTURE（PFM 头）
│   └── PFM body     （SPI 区域定义、SMBus 规则等）
└── [pfm_total_size 起]  PBC 压缩包
    ├── PBC_HEADER
    ├── active_bitmap
    ├── comp_bitmap
    └── 压缩页数据（按页存放）
```

`decompress_capsule()` 先读 **Capsule 内 PFM 头** 得到 body 范围，再计算 **`pbc_offset = cap_pfm_offset + pfm_total_size`**，在该偏移读取 `PBC_HEADER` 并校验。

LMS 路径下签名块为 **5120 字节**（`LMS_PFM_SIG_BLOCK_SIZE`），上述 `0x400` 需替换为 `0x1400`，逻辑相同。

---

## 3. `decompress_capsule()` 主流程

```mermaid
flowchart TD
    A[确定 read_address] --> B[定位 cap_pfm_offset]
    B --> C[读 PFM_STRUCTURE]
    C --> D[计算 pbc_offset 并读 PBC_HEADER]
    D --> E{is_pbc_valid?}
    E -->|否| FAIL[Failure]
    E -->|是| F[while 遍历 PFM body]

    F --> G{PFMDefinitionType}
    G -->|SMBUS_RULE| H[跳过规则条目]
    G -->|SPI_REGION| I[见 §5 判断是否解压]
    G -->|其他| J[结束遍历]

    I --> K[decompress_spi_region]
    H --> F
    K --> F
    J --> L{decomp_type 含 STATIC?}
    L -->|是| M[update_active_pfm 拷贝 Active PFM]
    L -->|否| OK[Success]
    M --> OK
```

### 3.1 `decomp_type` 参数

| 掩码 | 含义 | 典型调用 |
|------|------|----------|
| `DECOMPRESSION_STATIC_REGIONS_MASK` (`0b1`) | 只处理 **静态** SPI 区 | 普通更新（无 `DynamicUpdate`） |
| `DECOMPRESSION_DYNAMIC_REGIONS_MASK` (`0b10`) | 只处理 **动态** SPI 区 | — |
| `DECOMPRESSION_STATIC_AND_DYNAMIC_REGIONS_MASK` (`0b11`) | 静态 + 动态 | recovery → active、`DynamicUpdate` 更新 |

静态/动态判定见 §5.2（由 `PFM_SPI_DEFINITION.ProtectLevelMask` 决定）。

### 3.2 遍历结束后：`update_active_pfm()`

若 `decomp_type` 包含 **STATIC**，在解压完静态固件区后，将 Capsule 里的 **Signed PFM**（含签名链）按页对齐 **擦除并拷贝** 到 `manifest->active_pfm_addr`，使 Active 区的 PFM 元数据与 capsule 一致。

---

## 4. 单区解压：`decompress_spi_region()`

对每个满足条件的 SPI 区域，调用一次 `decompress_spi_region(manifest, pbc, pbc_offset, RegionStartAddress, RegionEndAddress)`。

```mermaid
flowchart LR
    subgraph PBC 包内布局
        H[PBC_HEADER]
        AB[active_bitmap]
        CB[comp_bitmap]
        PL[压缩页数据]
    end
    H --> AB --> CB --> PL

    subgraph 三步
        E1[decompression_erase 按位图擦除]
        E2[decompression_write 按位图写页]
    end
    AB --> E1
    CB --> E2
    PL --> E2
```

### 4.1 位图与页粒度

- **页大小**：`PBC_PAGE_SIZE` / `PAGE_SIZE` = **4096 字节**（`0x1000`）。
- **`bitmap_nbit`**：位图总 **位数**（须为 8 的倍数）；字节数 = `bitmap_nbit / 8`。
- 目标区内第 `N` 页对应位图第 `N` 位：`RegionStartAddress / PAGE_SIZE` 起，到 `RegionEndAddress / PAGE_SIZE` 止。

### 4.2 `decompression_erase`（active_bitmap）

1. 从 Flash 读取 **active_bitmap**。
2. 在 `[RegionStart, RegionEnd)` 对应页范围内，若某位为 **1**，表示该页需要先 **擦除**。
3. 将连续为 1 的页合并为区间，调用 `pfr_spi_erase_region()`。

作用：更新前清空将要写入的 Flash 页，避免旧数据残留。

### 4.3 `decompression_write`（comp_bitmap + 压缩流）

1. 从 **`decomp_src_addr = pbc_offset + sizeof(PBC_HEADER) + 2 * bitmap_size`** 起按页读压缩数据。
2. 遍历 **comp_bitmap** 每一位（与目标区页对齐）：
   - 位为 **1**：从 `decomp_src_addr` 读 **一页** 写到目标 Flash `dest_addr`，然后 `decomp_src_addr += PAGE_SIZE`。
   - 位为 **0**：目标地址仍前进一页，**不从压缩流取页**（该页保持擦除后状态或由打包工具约定填充，见 `pattern`）。
3. `dest_addr` 从 `RegionStartAddress` 递增到 `RegionEndAddress`。

这是 Intel PBC 的 **“页级位图 + 顺序压缩页流”** 格式，不是通用 zlib/lz4 流。

---

## 5. `PFM_SPI_DEFINITION` 的作用

PFM body 中类型为 **`SPI_REGION`（`PFMDefinitionType == 0x1`）** 的条目描述：**Capsule 要把哪一段 Flash、以什么策略解压**。`decompress_capsule()` 每读到一条，就用其中的地址和属性决定是否调用 `decompress_spi_region()`。

```c
typedef struct PFMSPIDEFINITION {
    uint8_t PFMDefinitionType;          // 须为 SPI_REGION (0x1)
    struct { ... } ProtectLevelMask;    // 静态/动态、恢复级别
    struct { ... } HashAlgorithmInfo;   // 是否带 SHA256/384 hash（影响遍历步长）
    uint32_t Reserved;
    uint32_t RegionStartAddress;        // 目标 Flash 起始（绝对地址）
    uint32_t RegionEndAddress;          // 目标 Flash 结束（开区间或末地址，与代码一致）
} PFM_SPI_DEFINITION;
```

### 5.1 各字段含义

| 字段 | 作用 |
|------|------|
| **`PFMDefinitionType`** | 必须为 `SPI_REGION`，本条目才是 Flash 区域定义；`SMBUS_RULE` 等只跳过不解压。 |
| **`ProtectLevelMask.ReadAllowed`** | 为 1 才可能是静态/动态区；为 0 的条目不会进入解压逻辑。 |
| **`ProtectLevelMask.WriteAllowed`** | **0** → **静态区**（固件镜像，如 kernel/fit）；**1** → **动态区**（可写配置区等）。 |
| **`RecoverOnFirst/Second/ThirdRecovery`** | 在启用 checkpoint recovery 时，recovery 路径第 1/2/3 次恢复是否更新该区；未启用时 recovery 也更新所有区。 |
| **`HashAlgorithmInfo.SHA256/384HashPresent`** | 本条在 PFM 中是否附带 hash；**只影响遍历 PFM body 时的偏移步长**，不参与位图计算。 |
| **`RegionStartAddress` / `RegionEndAddress`** | 解压目标在 **BMC 或 PCH SPI Flash** 上的地址范围，传给 `decompress_spi_region()`。 |

### 5.2 静态区 vs 动态区

代码判定（`is_spi_region_static` / `is_spi_region_dynamic`）：

| 类型 | 条件 | `decomp_type` 要求 |
|------|------|-------------------|
| **静态** | `ReadAllowed && !WriteAllowed` | `DECOMPRESSION_STATIC_REGIONS_MASK` |
| **动态** | `ReadAllowed && WriteAllowed` | `DECOMPRESSION_DYNAMIC_REGIONS_MASK`，且 **`RegionStartAddress != manifest->staging_address`**（避免把 staging 源区当目标覆盖） |

### 5.3 与认证文档的关系

同一 `PFM_SPI_DEFINITION` 在 [verify.md](./verify.md) 的 **PFM SPI Region 校验** 中用于：对 `RegionStart`～`RegionEnd` 算 hash 并与 PFM 内嵌 hash 比对。  
在 **PBC 解压** 中用于：把 Capsule 里压缩数据还原到 **相同地址范围**。二者地址必须一致，否则“验得过、写不对”或反之。

---

## 6. `PBC_HEADER` 各成员作用

```c
typedef struct {
    uint32_t tag;           // 魔数
    uint32_t version;       // 格式版本
    uint32_t page_size;     // 页大小
    uint32_t pattern_size;  // 填充模式长度
    uint32_t pattern;       // 填充字节（如 0xFF）
    uint32_t bitmap_nbit;   // 位图总位数
    uint32_t payload_len;   // 压缩载荷长度
    uint32_t _reserved[25];
} PBC_HEADER;
```

| 成员 | 固件中的使用 | 说明 |
|------|----------------|------|
| **`tag`** | `is_pbc_valid()` 须等于 **`0x5F504243`**（`PBC_COMPRESSION_TAG`，ASCII `"_PBC"`） | 标识 PBC 头合法 |
| **`version`** | 须等于 **`2`**（`PBC_VERSION`） | 与打包工具生成的 PBC v2 一致 |
| **`page_size`** | 须等于 **`0x1000`**（`PBC_PAGE_SIZE`） | 与解压按页循环一致 |
| **`pattern_size`** | 当前 C 实现 **未在解压路径读取** | Intel 格式字段；空洞页语义由 **comp_bitmap=0** 体现，擦除后 Flash 常为 `0xFF` |
| **`pattern`** | 同上，定义为 **`0xFF`**（`PBC_PATTERN`） | 与 `pattern_size` 配套，供工具链描述未传输页 |
| **`bitmap_nbit`** | 计算 `bitmap_size = bitmap_nbit / 8`；**必须为 8 的倍数** | 决定 active/comp 两张位图各多长；过大（> 2 页位图缓冲）会拒绝 |
| **`payload_len`** | 当前实现 **未单独校验长度** | 描述压缩载荷规模；实际拷贝页数由 **comp_bitmap 中 1 的个数** 与区域页范围决定 |
| **`_reserved`** | 忽略 | 保留 |

### 6.1 PBC 头后的数据排列

以 **`pbc_offset`**（PBC 头在 Capsule 内的偏移）为基准：

| 偏移 | 内容 |
|------|------|
| `pbc_offset + 0` | `PBC_HEADER` |
| `pbc_offset + sizeof(PBC_HEADER)` | **active_bitmap**（`bitmap_nbit/8` 字节） |
| 再 + `bitmap_size` | **comp_bitmap**（同样长度） |
| 再 + `bitmap_size` | **压缩页数据**（`decomp_src_addr`，仅 comp 位为 1 的页从此顺序取出） |

---

## 7. 端到端数据流（单 SPI 区）

```mermaid
sequenceDiagram
    participant Cap as Capsule（staging/recovery）
    participant ROT as ROT intel_pfr_pbc
    participant Tar as 目标 Flash（BMC/PCH Active）

    ROT->>Cap: 读 PFM body → RegionStart/End
    ROT->>Cap: 读 PBC_HEADER + 位图
    ROT->>Tar: active_bitmap=1 的页 → 擦除
    loop 每一页 in RegionStart..End
        alt comp_bitmap 位 = 1
            ROT->>Cap: 读压缩流一页
            ROT->>Tar: 写入 dest 页
        else 位 = 0
            ROT->>Tar: 仅推进地址（不写压缩流）
        end
    end
    ROT->>Cap: update_active_pfm 拷贝 PFM 到 active_pfm_addr
```

---

## 8. 当前工程说明

本仓库默认 **未开启** `CONFIG_SEAMLESS_UPDATE`、`CONFIG_AFM_SPEC_VERSION == 4` 时，`decompress_capsule()` **不会** 走 FVM / AFM 分支，仅处理：

- `SMBUS_RULE`（跳过）
- `SPI_REGION`（PBC 解压）
- 最后 **`update_active_pfm()`**（静态掩码时）

若后续启用 Seamless / AFM v4，会在同一函数中增加 `FVM_ADDR_DEF`、`AFM_ADDR_DEF` 等分支，主流程仍以本文 **PBC + SPI_REGION** 为准。

---

## 9. 相关源码

| 文件 | 函数 / 类型 |
|------|-------------|
| `intel_pfr_pbc.c` | `decompress_capsule`、`decompress_spi_region`、`decompression_erase/write`、`update_active_pfm` |
| `intel_pfr_pfm_manifest.h` | `PFM_SPI_DEFINITION`、`PFM_STRUCTURE` |
| `intel_pfr_definitions.h` | `PBC_*` 常量、`DECOMPRESSION_*` 掩码 |
| `intel_pfr_update.c` | 更新 Active 时调用 `decompress_capsule` |
| `intel_pfr_recovery.c` | recovery → active 时调用 `decompress_capsule` |
