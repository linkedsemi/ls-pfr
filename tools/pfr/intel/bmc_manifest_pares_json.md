# `bhs_pfr_bmc_manifest.json` 参数解析

本文基于下面这条实际构建命令来说明：

```bash
python3 -m intelprot.bmc -m birchstream/bhs_pfr_bmc_manifest.json -r bhs
```

目标是说明三件事：

1. `birchstream/bhs_pfr_bmc_manifest.json` 里每个参数的含义。
2. 这些参数在 `intelprot.bmc` 构建流程里怎么被使用。
3. 它们最终和 `obmc-OBMC-bhs-xxx-pfr-final.bin` 的哪个区域有关。

---

## 1. 先看这条命令会产出什么

这条命令最终走的是：

- `intelprot/bmc.py` 的 `main()`
- `BMC_Build.set_manifest()`
- `BMC_Build.build_image()`
- `pfr_bmc_image.build_pfr_image()`

构建过程中会生成这些关键文件：

```text
obmc-pfm.bin
-> obmc-pfm_signed.bin
-> obmc-image-pfm_signed.bin
-> obmc-OBMC-bhs-xxx_update_capsule.bin
-> obmc-OBMC-bhs-xxx-pfr-final.bin
```

最终最重要的两个输出通常在 `Output/` 下：

- `obmc-OBMC-bhs-xxx_update_capsule.bin`
- `obmc-OBMC-bhs-xxx-pfr-final.bin`

其中：

- `obmc-OBMC-bhs-xxx-pfr-final.bin` 以原始 `OBMC-bhs-xxx.bin` 为底板
- 然后把 `pfm` 分区替换成 `obmc-pfm_signed.bin`
- 再把 `rc-image` 分区替换成 `obmc-OBMC-bhs-xxx_update_capsule.bin`

---

## 2. manifest 到最终 bin 的关系图

```mermaid
flowchart TD
    A[bhs_pfr_bmc_manifest.json] --> B[build_image]
    A --> C[image-parts]
    A --> D[i2c-rules]

    B --> E[obmc-pfm.bin]
    C --> E
    D --> E

    E --> F[obmc-pfm_signed.bin]

    C --> G[obmc-pbc.bin]
    C --> H[obmc-bmc_compressed.bin]

    F --> I[obmc-bmc_unsigned_cap.bin]
    G --> I
    H --> I

    I --> J[obmc-OBMC-bhs-xxx_update_capsule.bin]

    F --> K[写入最终 bin 的 pfm 区]
    J --> L[写入最终 bin 的 rc-image 区]

    M[原始 OBMC-bhs-xxx.bin] --> N[obmc-OBMC-bhs-xxx-pfr-final.bin]
    K --> N
    L --> N
```

---

## 3. 顶层 JSON 结构

当前 manifest 有 3 个顶层对象：

```json
{
  "build_image": { ... },
  "image-parts": [ ... ],
  "i2c-rules": [ ... ]
}
```

它们的职责分别是：

- `build_image`
  - 描述版本号、签名身份、输入固件名等“全局构建参数”
- `image-parts`
  - 描述 flash 分区布局，以及哪些区域需要放进 PFM、需要 hash、需要压缩
- `i2c-rules`
  - 描述 SMBus / I2C allowlist 规则，这些规则会被编码进 PFM body

---

## 4. `build_image` 字段逐项说明

### 4.1 总览表

| 字段 | 当前值示例 | 含义 | 在脚本里的用途 | 最终是否进入 bin | 进入哪里 |
|------|------------|------|----------------|------------------|----------|
| `root_private_key` | `rk384_prv.pem` | Root 私钥名 | 当前这条命令的构建路径里基本未直接使用这个字段值 | 否 | 不直接落盘 |
| `csk_private_key` | `csk384_prv.pem` | CSK 私钥名 | 当前这条命令的构建路径里基本未直接使用这个字段值 | 否 | 不直接落盘 |
| `platform_name` | `obmc` | 平台名/输出文件名前缀 | 决定中间文件和输出文件前缀 | 否 | 不直接落盘 |
| `mtd_firmware` | `OBMC-bhs-xxx.bin` | 输入原始 BMC flash 镜像 | 作为基础镜像读取并复制 | 间接是 | 整个最终 bin 的基础内容 |
| `csk_id` | `0x1` | CSK Key ID | 写入签名头 Block1 的 CSK Entry | 是 | `pfm` 和 `rc-image` 的签名头里 |
| `build_major` | `0x0` | 主版本号 | 写入 PFM header | 是 | `pfm` PC 中；也复制进 `rc-image` 内嵌 PFM |
| `build_minor` | `0x4d` | 次版本号 | 写入 PFM header | 是 | 同上 |
| `build_num` | `0xddcabb08` | Build 编号 | 写入 PFM header | 是 | 同上 |
| `svn` | `0x1` | Security Version Number | 写入 PFM header | 是 | 同上 |
| `bkc_version` | `0x1` | BKC 版本号 | 写入 PFM header | 是 | 同上 |
| `afm_header` | `afm_header_addr.bin` | AFM header 文件 | 当前这条构建路径未使用 | 否 | 当前命令下不落盘 |
| `afm_active_capsule` | `afm_active_capsule.bin` | AFM active capsule 文件 | 当前这条构建路径未使用 | 否 | 当前命令下不落盘 |

---

### 4.2 需要特别说明的几个字段

#### `mtd_firmware`

这是**最重要的输入文件**。

它决定了：

- `build_pfm()` 在哪些 offset 上取原始数据做 hash
- `build_update_capsule()` 从哪些区域抽取 4KB page 生成 `bmc_compressed.bin`
- 最终 `obmc-OBMC-bhs-xxx-pfr-final.bin` 的“底板内容”是什么

可以理解为：

```text
最终 bin
= 原始 mtd_firmware
  + 覆盖写入 pfm 分区
  + 覆盖写入 rc-image 分区
```

#### `csk_id`

这个字段不会出现在 PFM body 里，而是会进入**签名认证头**。

它会被用于：

- 签 `obmc-pfm.bin` 时写入 `obmc-pfm_signed.bin` 的 `Block1 CSK Entry`
- 签 `obmc-bmc_unsigned_cap.bin` 时写入 `obmc-OBMC-bhs-xxx_update_capsule.bin` 的 `Block1 CSK Entry`

所以它最终会在两个地方出现：

1. 最终 bin 的 `pfm` 分区签名头
2. 最终 bin 的 `rc-image` 分区签名头

#### `build_major` / `build_minor` / `build_num` / `svn` / `bkc_version`

这些字段会进入 **PFM header**。

也就是说，它们不是写进外层 `Block0/Block1`，而是写进：

- `obmc-pfm.bin` 的 32-byte PFM header
- 然后跟着 `obmc-pfm_signed.bin` 进入最终 bin 的 `pfm` 区
- 同时这份 signed PFM 又会被打进 update capsule，所以也会在 `rc-image` 的 capsule 内容中再出现一份

因此它们在最终镜像中**至少出现两次**：

1. `pfm` 区里的 signed PFM
2. `rc-image` 区里的 update capsule 内嵌 signed PFM

#### `root_private_key` / `csk_private_key`

按字段名字理解，它们应该告诉脚本使用哪个 PEM 文件。

但对你这条命令当前走到的 `pfr_bmc_image` 分支来说，脚本实际使用的是：

```text
intelprot/keys/<manifest目录>/key_root_prv.pem
intelprot/keys/<manifest目录>/key_csk_prv.pem
```

而不是直接读取 JSON 里的这两个文件名去拼路径。

因此在当前脚本实现下，这两个字段更像是：

- 模板信息
- 供人阅读的描述

而**不是当前分支的真实 key 路径来源**。

#### `afm_header` / `afm_active_capsule`

当前这条命令走的是：

- `pfr_bmc_image.build_pfr_image()`

不是带 AFM 拼接的：

- `BHS_PFR_BMC_AFM`

所以在**当前命令路径**里：

- `afm_header`
- `afm_active_capsule`

不会被真正消费，也不会落入最终 `pfr-final.bin`。

---

## 5. `image-parts` 字段逐项说明

`image-parts` 定义的是 flash 分区表，也是整个构建的核心。

每个分区项大致长这样：

```json
{
  "name": "u-boot",
  "index": 0,
  "offset": "0",
  "size": "0x1400",
  "prot_mask": 29,
  "pfm": 1,
  "hash": 1,
  "compress": 1
}
```

### 5.1 通用字段含义

| 字段 | 含义 | 脚本如何使用 | 和最终 bin 的关系 |
|------|------|--------------|-------------------|
| `name` | 分区逻辑名称 | 用来识别 `pfm` 和 `rc-image` 特殊分区 | 决定哪些分区会被替换 |
| `index` | 分区序号 | 当前脚本基本只作元数据使用 | 对最终 bin 位置影响很小 |
| `offset` | 分区起始偏移 | 决定读取源镜像的位置，也决定最终写回位置 | 直接决定该分区在最终 bin 的地址 |
| `size` | 分区大小 | 决定 hash 范围、压缩范围、保留空间 | 直接决定该分区覆盖长度 |
| `prot_mask` | PFM 里的保护属性位图 | 写入 PFM SPI region definition | 存在于 PFM body 中 |
| `pfm` | 是否把该分区写入 PFM 规则 | `1` 就生成一条 PFM SPI 定义 | 存在于 PFM body 描述中 |
| `hash` | 是否对该区域生成摘要 | 非 0 时在 PFM 中附加 hash | 存在于 PFM body 及运行时校验逻辑中 |
| `compress` | 是否纳入 update capsule 压缩负载 | `1` 时参与 `bmc_compressed.bin` 和 PBC bitmap | 体现在 `rc-image` 的 capsule payload |

---

### 5.2 `name`

`name` 的主要用途有两个：

1. 给 PFM 规则和调试输出提供可读名称
2. 让脚本识别两个“特殊分区”：
   - `pfm`
   - `rc-image`

脚本会专门扫描：

- `name == "pfm"`，得到 `self.pfr_pfm_offset`
- `name == "rc-image"`，得到 `self.pfr_capsule_offset`

所以这两个名字非常关键，因为它们决定：

- signed PFM 写回最终 bin 的哪里
- signed update capsule 写回最终 bin 的哪里

---

### 5.3 `offset` 和 `size`

这两个字段直接定义 flash 区域边界。

它们同时影响三件事：

1. `build_pfm()` 里该区域的 start/end 会被写入 PFM SPI definition
2. `hash != 0` 时，脚本会从 `mtd_firmware[offset : offset+size]` 读取内容计算 hash
3. `compress == 1` 时，脚本会从这个范围里按 4KB 页面提取内容进入 capsule payload

所以：

- `offset` / `size` 是“运行时校验范围”的来源
- 也是“update capsule 压缩范围”的来源
- 还是“最终 bin 分区位置”的来源

---

### 5.4 `pfm`

`pfm = 1` 表示这个分区要被写入 PFM body。

脚本会为它生成一条：

- `PFM_SPI` 规则头
- 后面可选跟随 hash 数据

如果 `pfm = 0`，这个分区不会出现在 PFM 的 SPI region 列表里，也不会被板端按 PFM 规则去校验。

在当前 manifest 里，各个分区几乎都设置了 `pfm = 1`。

---

### 5.5 `hash`

`hash` 表示该分区是否要在 PFM 中携带摘要。

逻辑上：

- `0` 表示不带 hash
- 非 `0` 表示需要 hash

但要注意：

- 对 PFR 3 / ECDSA-384，脚本会把非 0 的值统一转成 `2`
- 也就是最终写进 PFM 的并不是原始 JSON 数字，而是：
  - `1` -> PFR2 时表示 SHA256
  - `2` -> PFR3 时表示 SHA384

因此 `hash` 字段的真实含义是：

- “这个区域要不要参与 PFM 区域摘要校验”
- 而具体用 SHA256 还是 SHA384，是脚本根据 PFR 版本决定的

它最终落在两个地方：

1. PFM body 里该 SPI region definition 的 `hash` 标志位
2. 如果使能 hash，则后面紧跟该区域的摘要数据

对你当前命令而言，最关键的例子是：

- `fit-image-a`

如果它的 `hash != 0`，脚本就会读取 `mtd_firmware` 中这个区间，计算 SHA384，写进 PFM。板端验证时也会重新计算这一段再比较。

---

### 5.6 `compress`

`compress = 1` 表示该区域要参与 update capsule 的 page-based payload 构建。

脚本会按 4KB 页遍历这个区域：

- 把需要擦除的页记录到 `erase_bitmap`
- 把非全 `0xFF` 的页写入 `bmc_compressed.bin`
- 同时在 `comp_bitmap` 标记“哪些页真的有内容”

这些内容最终进入：

- `obmc-pbc.bin`
- `obmc-bmc_compressed.bin`
- 再一起打包进 `obmc-bmc_unsigned_cap.bin`
- 最终成为 `rc-image` 区的 update capsule 内容

所以 `compress` 不影响 `pfm` 区，而是主要影响 `rc-image` 区。

---

### 5.7 `prot_mask`

`prot_mask` 会直接写进 PFM 的 SPI region 定义头。

它不改变分区内容本身，而是定义该区域在 PFM 里的保护属性。

换句话说：

- 它不是“写到原始固件分区里”
- 而是“写到 PFM 规则里，供板端解释这个区域该怎么保护”

因此它最终落盘位置是：

1. `pfm` 区中的 signed PFM 里的 PFM body
2. `rc-image` 区里的 update capsule 内嵌 signed PFM

---

### 5.8 `index`

当前脚本会读取 `index`，但在这条构建路径里，它基本没有参与核心计算。

更准确地说：

- 它主要是分区顺序/元数据
- 当前代码真正决定特殊行为的是 `name`

所以：

- `index` 本身不会独立写进最终 bin 的固定结构字段
- 它更多是帮助 manifest 保持分区表可读、有序

---

## 6. 当前 `image-parts` 和最终 bin 分区的对应关系

下面按你当前 manifest 的内容，说明每个分区和最终 bin 的关系。

| 分区名 | offset | size | `pfm` | `hash` | `compress` | 在最终 `pfr-final.bin` 中的结果 |
|--------|--------|------|------|--------|------------|-------------------------------|
| `u-boot` | `0x0` | `0x1400` | 1 | 1 | 1 | 原始内容保留；PFM 里有规则；还参与 capsule payload |
| `u-boot-env` | `0x1400` | `0x200` | 1 | 0 | 1 | 原始内容保留；PFM 里有规则；参与 capsule payload |
| `fit-image-a` | `0x1600` | `0x2ca0` | 1 | 1 | 1 | 原始内容保留；PFM 里保存其 hash；参与 capsule payload |
| `rwfs` | `0x2e000` | `0x12000` | 1 | 0 | 1 | 原始内容保留；PFM 里有规则；参与 capsule payload |
| `pfm` | `0x40000` | `0x2000` | 1 | 0 | 0 | 会被 `obmc-pfm_signed.bin` 覆盖写入 |
| `rc-image` | `0x42000` | `0x10000` | 1 | 0 | 0 | 会被 signed update capsule 覆盖写入 |
| `image-stg` | `0x52000` | `0x43000` | 1 | 0 | 0 | 原始内容保留；PFM 里有规则；不参与 capsule payload |
| `afm-rcv` | `0x94000` | `0x20000` | 1 | 0 | 0 | 原始内容保留；PFM 里有规则；不参与 capsule payload |

这里最关键的是：

- `pfm` 分区不是直接从原始 `mtd_firmware` 复制，而是会被新生成的 `signed PFM` 覆盖
- `rc-image` 分区也不是直接保留，而是会被新生成的 `signed update capsule` 覆盖
- 其余多数分区保持原始镜像内容，但它们的规则、hash、压缩信息会通过 manifest 影响 `pfm` 和 `rc-image`

---

## 7. `i2c-rules` 字段逐项说明

每条 `i2c-rules` 长这样：

```json
{
  "bus-id": 3,
  "rule-id": 3,
  "address": "0xD0",
  "cmd-allowlist": ["0x00", "0x01", "..."]
}
```

### 7.1 字段说明

| 字段 | 含义 | 脚本如何使用 | 最终落盘位置 |
|------|------|--------------|--------------|
| `bus-id` | I2C/SMBus 总线号 | 写入 PFM I2C rule | `pfm` 区内的 PFM body |
| `rule-id` | 规则编号 | 写入 PFM I2C rule | 同上 |
| `address` | 从设备地址 | 转为整数后写入 PFM I2C rule | 同上 |
| `cmd-allowlist` | 允许命令列表 | 转换成 32 字节 bitmap | 同上 |

### 7.2 它们最终放在哪里

这些规则不会单独占一个 flash 分区。

它们会被编码成一串 `PFM_I2C` 记录，追加在 PFM body 末尾：

```text
PFM header
+ SPI region definitions
+ 可选 region hash 数据
+ I2C rules 序列化结果
+ padding
```

因此：

- 它们首先进入 `obmc-pfm.bin`
- 再进入 `obmc-pfm_signed.bin`
- 最终出现在 `pfr-final.bin` 的 `pfm` 区
- 同时因为 `signed PFM` 又被打进 update capsule，所以它们在 `rc-image` 区里也会再出现一份

---

## 8. 这些参数在最终 bin 里“落到哪儿”

这个问题可以按四类理解。

### 8.1 只影响构建，不直接落盘

这类字段主要是“告诉脚本怎么构建”，但不会作为明文字段写进最终镜像：

- `platform_name`
- `root_private_key`
- `csk_private_key`
- `afm_header`（当前命令路径）
- `afm_active_capsule`（当前命令路径）

其中：

- `root_private_key` / `csk_private_key` 会影响签名结果
- 但私钥内容本身绝不会写进最终 bin

---

### 8.2 落在 `pfm` 区签名头里

这类字段不会进入 PFM body，而是影响 `Block0/Block1`：

- `csk_id`
- Root/CSK 私钥对应的公钥信息
- 脚本固定选择的 `pc_type = 0x3`（BMC PFM）

它们最终位于：

- `pfm` 区起始处的认证头

可粗略理解为：

```text
pfm @ 0x40000
|
+-- Block0/Block1      <- csk_id、公钥、签名
+-- PFM Protected Content
```

---

### 8.3 落在 `pfm` 区的 PFM body 里

这类字段最终体现在 PFM 内容中：

- `svn`
- `bkc_version`
- `build_major`
- `build_minor`
- `build_num`
- `image-parts[].offset`
- `image-parts[].size`
- `image-parts[].prot_mask`
- `image-parts[].hash`
- `i2c-rules[*]`

它们最终位于：

- `pfm` 区里的 signed PFM 的 PC 区域

更细一点：

```text
pfm 区
= [认证头 0x400 bytes]
  + [PFM header 32 bytes]
  + [SPI region definitions]
  + [region hash 数据]
  + [I2C rules]
  + [padding]
```

---

### 8.4 落在 `rc-image` 区里

`rc-image` 里是一个**外层 signed update capsule**。

所以与 update capsule 有关的字段会出现在这里，包括：

- `csk_id`
- 签名用公钥/签名结果
- `compress = 1` 参与生成的 `bmc_compressed.bin`
- `image-parts` 带来的 PBC 位图信息
- 整个 `signed PFM`

可理解为：

```text
rc-image @ 0x42000
|
+-- 外层 Block0/Block1
+-- capsule PC
    |
    +-- signed PFM
    +-- PBC
    +-- compressed payload
```

因此：

- `build_image` 中的版本号字段会因为内嵌 signed PFM 再次出现在 `rc-image`
- `i2c-rules` 也会因为内嵌 signed PFM 再次出现在 `rc-image`
- `compress` 和 PBC 相关字段只会体现在 `rc-image` 的 capsule payload 中

---

## 9. 结合当前命令，最实用的理解方式

如果你只想快速理解这个 manifest，可以把它看成下面 3 组参数：

### 9.1 “版本和签名身份”

对应字段：

- `csk_id`
- `svn`
- `bkc_version`
- `build_major`
- `build_minor`
- `build_num`

作用：

- 决定 signed PFM 和 signed capsule 里面写什么版本信息、用哪个 CSK 身份签

### 9.2 “flash 分区布局”

对应字段：

- `image-parts[].name`
- `image-parts[].offset`
- `image-parts[].size`

作用：

- 决定最终 `pfr-final.bin` 的分区位置
- 决定 PFM 里要描述哪些区域
- 决定 capsule 要从哪些区域抽取数据

### 9.3 “校验和更新策略”

对应字段：

- `image-parts[].pfm`
- `image-parts[].hash`
- `image-parts[].compress`
- `image-parts[].prot_mask`
- `i2c-rules[*]`

作用：

- 决定板端要校验哪些区域
- 决定哪些区域的 hash 会进入 PFM
- 决定哪些页面会进入 recovery/update capsule
- 决定 I2C allowlist 如何被编码进 PFM

---

## 10. 一个重要提醒

本文是按**当前 `birchstream/bhs_pfr_bmc_manifest.json` 的实际内容**来解释的。

你当前 manifest 里有一项：

- `fit-image-a.size = 0x2ca0`

如果这个值本来期望是 `0x2ca00`，那么会直接影响：

- PFM 里该区域记录的结束地址
- `fit-image-a` 的 hash 计算范围
- capsule 压缩时被抽取的页面范围

也就是说，`image-parts[].offset/size` 这类字段一旦写错，不只是“说明文档错”，而是会直接造成最终 `pfr-final.bin` 的认证内容不匹配。

---

## 11. 一句话总结

这个 manifest 可以理解为：

```text
它一方面描述“原始 BMC flash 分区怎么切”，
另一方面描述“哪些区域要写进 PFM、哪些要 hash、哪些要参与 recovery capsule”，
最后把这些规则变成：
1) pfm 区里的 signed PFM
2) rc-image 区里的 signed update capsule
3) 基于原始 mtd_firmware 生成的最终 pfr-final.bin
```

