# 依赖工具
- [intel-pfr-signing-utility](https://github.com/Intel-BMC/intel-pfr-signing-utility)

这是 Intel(R) Platform Firmware Resilience 的签名工具。ASPEED 针对该工具提交过一些 [pull requests](https://github.com/Intel-BMC/intel-pfr-signing-utility/pulls) 来修复问题，但这些修改目前还没有被上游合入。因此，在编译前建议先应用下面这些补丁。

这些补丁可以从 [AspeedTech-BMC/openbmc](https://github.com/AspeedTech-BMC/openbmc/tree/aspeed-master/meta-aspeed-sdk/meta-aspeed-pfr/recipes-intel/pfr/intel-pfr-signing-utility) 获取：

```text
0001-support-openssl-3.0.patch
0002-fix-verify-error-if-block1-b0sig-hashalg-set-to-sha384.patch
0003-Fix-signature-RS-extration-error.patch
```

# 密钥
## 生成 Root Key 和 Code Signing Key
- ECDSA 256

```bash
openssl ecparam -name secp256r1 -genkey -out rk_prv.pem
openssl ec -in rk_prv.pem -pubout -out rk_pub.pem
openssl ecparam -name secp256r1 -genkey -out csk_prv.pem
openssl ec -in csk_prv.pem -pubout -out csk_pub.pem
```

- ECDSA 384

```bash
openssl ecparam -name secp384r1 -genkey -out rk384_prv.pem
openssl ec -in rk384_prv.pem -pubout -out rk384_pub.pem
openssl ecparam -name secp384r1 -genkey -out csk384_prv.pem
openssl ec -in csk384_prv.pem -pubout -out csk384_pub.pem
```

## secp256r1（ECDSA 256）
- Root 私钥：`rk_prv.pem`
- Root 公钥：`rk_pub.pem`
- CSK 私钥：`csk_prv.pem`
- CSK 公钥：`csk_pub.pem`

## secp384r1（ECDSA 384）
- Root 私钥：`rk384_prv.pem`
- Root 公钥：`rk384_pub.pem`
- CSK 私钥：`csk384_prv.pem`
- CSK 公钥：`csk384_pub.pem`

# 生成 ROT Update Capsule
## `rot_update_capsule.xml` 和 `rot_update_capsule_secp384r1.xml`
- `svn`：`1`
- `pc_type`：`0`
- `csk_id`：`0`

## 执行方式
- 对镜像进行签名

```bash
intel-pfr-signing-utility -c rot_update_capsule.xml -o zephyr_signed.bin zephyr.bin -v
```

`zephyr_signed.bin` 就是签名后的 ast1060 固件 capsule。

# 生成 Decommission Capsule
## `dcc.xml` 和 `dcc_secp384r1.xml`
- `pc_type`：`512`
- `csk_id`：`0`

## 执行方式
- 先生成一个未签名 payload，内容为 128 字节的 `0`

```bash
dd if=/dev/zero of=dcc.bin count=128 bs=1
```

- 然后对镜像签名

```bash
intel-pfr-signing-utility -c dcc.xml -o dcc_signed.bin dcc.bin -v
```

`dcc_signed.bin` 就是签名后的 ROT decommission capsule。

# 生成 Key Cancellation Certificate
## `kcc.xml` 和 `kcc_secp384r1.xml`
- `block1` 中不包含 `cskey` 元素
- `pc_type`：`0`，表示用于 ROT update capsule 的 key cancellation

```text
0 ROT Update Capsule (0x100 + 0 = 0x100)
1 PCH PFM (0x100 + 1 = 0x101)
2 PCH Update Capsule (0x100 + 2 = 0x102)
3 BMC PFM (0x100 + 3 = 0x103)
4 BMC Update Capsule (0x100 + 4 = 0x104)
```

按照 Intel PFR 规范，`pc_type` 的实际取值范围应为 `0x100` 到 `0x104`。

但是如果 XML 配置文件中不存在 `cskkey` 元素，`intel-pfr-signing-utility` 会自动给 `pc_type` 加上 `0x100`。因此，当 XML 里配置的 `pc_type` 为 `0` 时，最终签名中会自动补成 `0x100`。

## 执行方式
- 先生成一个未签名 payload，前 4 字节表示要取消的 CSK ID，取值范围为 `0` 到 `127`，后面 124 字节保留并填 `0`

下面这条命令把取消 ID 设为 `1`：

```bash
echo -n -e \\x01\\x00\\x00\\x00 > kcc.bin
dd if=/dev/zero oflag=append conv=notrunc of=kcc.bin bs=1 count=124
```

- 根据需要修改 XML 中的 `pc_type`
- 对镜像签名

```bash
intel-pfr-signing-utility -c kcc.xml -o kcc_signed.bin kcc.bin -v
```

`kcc_signed.bin` 就是签名后的 key cancellation certificate。

# 生成 AFM 镜像和 Capsule
AFM 镜像和 capsule 可以通过 `intel_pfr` Python 模块生成。这里提供了一个示例配置文件 `afm_spdm-emu.json`，用于在 BMC 侧对 `spdm-emu` 做 attestation。

```bash
python3 -m intel_pfr.capsule afm -a afm_spdm-emu.json
```

**注意**：`ast1060-dcscm` 默认只分配了 `64KB` 的 AFM active 分区，但 `intel_pfr` 模块默认会生成 `128KB` 的 capsule。你可以修改 `capsule.py` 中相关代码来调整大小，或者扩大 AFM 分区，以便容纳更多 AFM measurement。

# BMC PFR 生成 Bin 文件结构

本节用于说明下面这条命令生成出来的各个 `bin` 文件结构：

```bash
python3 -m intelprot.bmc -m bhs_pfr_bmc_manifest.json -r bhs
```

下面的说明基于：

- `bhs_pfr_bmc_manifest.json`
- 输入的完整 BMC 镜像 `OBMC-bhs-xxx.bin`

## 输出文件

构建成功后，工具会生成这些文件：

- `Temp/obmc-pfm.bin`
- `Temp/obmc-pfm_signed.bin`
- `Temp/obmc-pbc.bin`
- `Temp/obmc-bmc_compressed.bin`
- `Temp/obmc-bmc_unsigned_cap.bin`
- `Output/obmc-OBMC-bhs-xxx_update_capsule.bin`
- `Output/obmc-OBMC-bhs-xxx-pfr-final.bin`

## 构建流程

`intelprot.bmc` 的主要流程如下：

1. 生成未签名的 PFM：`obmc-pfm.bin`
2. 生成 PBC 头和压缩载荷：`obmc-pbc.bin` 与 `obmc-bmc_compressed.bin`
3. 对 PFM 进行签名，得到：`obmc-pfm_signed.bin`
4. 把签名后的 PFM 写回完整 BMC 镜像中的 `pfm` 分区偏移位置
5. 将以下三部分直接拼接，生成未签名的 BMC update capsule：
   - 已签名 PFM
   - PBC
   - 压缩后的 BMC payload
6. 对未签名 capsule 进行签名，得到 `obmc-OBMC-bhs-xxx_update_capsule.bin`
7. 把签名后的 update capsule 写回完整 BMC 镜像中的 `rc-image` 分区偏移位置
8. 最终输出 `obmc-OBMC-bhs-xxx-pfr-final.bin`

## 最终镜像布局

最终文件 `Output/obmc-OBMC-bhs-xxx-pfr-final.bin` 是一个完整的 flash 镜像。它保留了 `OBMC-bhs-xxx.bin` 原始分区布局，但会把两个区域替换成 PFR 相关内容：

- `pfm` 分区被替换为签名后的 PFM
- `rc-image` 分区被替换为签名后的 BMC update capsule

`bhs_pfr_bmc_manifest.json` 中的分区布局如下：

| 分区 | 偏移 | 大小 | 说明 |
|------|------|------|------|
| `u-boot` | `0x00000000` | `0x00001400` | Bootloader 区域 |
| `u-boot-env` | `0x00001400` | `0x00000200` | U-Boot 环境区 |
| `fit-image-a` | `0x00001600` | `0x0002ca00` | 主 BMC 固件区域 |
| `rwfs` | `0x0002e000` | `0x00012000` | 可读写文件系统 |
| `pfm` | `0x00040000` | `0x00002000` | 这里写入签名后的 PFM |
| `rc-image` | `0x00042000` | `0x00010000` | 这里写入签名后的 update capsule |
| `image-stg` | `0x00052000` | `0x00043000` | staging 区域 |
| `afm-rcv` | `0x00094000` | `0x00020000` | AFM recovery 区域 |

最终镜像总大小为：

```text
0x000b4000 bytes
```

所以最终镜像可以理解成：

```text
obmc-OBMC-bhs-xxx-pfr-final.bin
|
+-- 原始完整 BMC 镜像内容
|   |
|   +-- 普通分区内容保持不变
|   +-- pfm @ 0x00040000 被替换为 signed PFM
|   +-- rc-image @ 0x00042000 被替换为 signed update capsule
```

## Signed PFM 结构

未签名的 PFM 文件为 `Temp/obmc-pfm.bin`，其结构如下：

```text
obmc-pfm.bin
|
+-- PFM header
|   +-- PFM tag
|   +-- SVN
|   +-- BKC version
|   +-- build major/minor
|   +-- build number
|   +-- total PFM size
+-- PFM body
|   +-- 来自 `image-parts` 的 SPI 区域记录
|   +-- 对 `hash != 0` 区域生成的可选 hash
|   +-- 来自 `i2c-rules` 的 I2C 规则记录
+-- padding，使总长度对齐到 128 字节
```

随后 `intel-pfr-signing-utility` 会对它签名，生成 `Temp/obmc-pfm_signed.bin`。

注意：`obmc-pfm_signed.bin` 内部精确的认证块格式由 `intel-pfr-signing-utility` 生成。从 BMC 镜像拼装角度看，它可以被当成一个整体的 signed blob。

## PBC 结构

`Temp/obmc-pbc.bin` 是 update capsule 逻辑使用的 PBC 头和位图信息。

结构如下：

```text
obmc-pbc.bin
|
+-- tag (`_PBC`)
+-- version
+-- page size (`0x1000`)
+-- pattern size
+-- pattern value (`0xFF`)
+-- bitmap size
+-- compressed payload length
+-- reserved bytes
+-- erase bitmap
+-- compression bitmap
```

这些位图都以 `4KB` 页面为粒度。

- `erase bitmap` 表示哪些页面属于可压缩区域
- `compression bitmap` 表示哪些页面实际被写入到了压缩载荷中

在扫描 payload 时，工具会排除以下区域：

- `pfm` 分区
- `rc-image` 分区

## 压缩载荷结构

`Temp/obmc-bmc_compressed.bin` 不是像 `zip` 或 `gzip` 那样的通用压缩流。

它更准确地说是一个按页面打包的 payload。工具会遍历 `manifest` 中所有 `compress = 1` 的分区：

- `u-boot`
- `u-boot-env`
- `fit-image-a`
- `rwfs`

对于每个 `4KB` 页面：

- 如果整页全是 `0xFF`，则跳过
- 如果页面里有有效数据，就把原始 `4KB` 页面追加到 `obmc-bmc_compressed.bin`
- 同时在 PBC 的 compression bitmap 中记录该页存在

因此这个文件更适合理解为：

```text
obmc-bmc_compressed.bin
|
+-- 原始 4KB 页面 #A
+-- 原始 4KB 页面 #B
+-- 原始 4KB 页面 #C
+-- ...
```

## 未签名与已签名 Update Capsule 结构

未签名的 update capsule 是 `Temp/obmc-bmc_unsigned_cap.bin`，它是通过直接拼接生成的：

```text
obmc-bmc_unsigned_cap.bin
|
+-- obmc-pfm_signed.bin
+-- obmc-pbc.bin
+-- obmc-bmc_compressed.bin
```

然后 `intel-pfr-signing-utility` 会对这个未签名 capsule 做签名，生成：

```text
Output/obmc-OBMC-bhs-xxx_update_capsule.bin
```

这个签名后的 capsule 随后会被写入最终完整 flash 镜像中的：

```text
rc-image offset = 0x00042000
```

## 一句话总结

如果只记住一个结论，那最终的 BMC PFR 镜像就是：

```text
final full image
= 原始 OBMC 完整镜像
+ PFM 分区写入 signed PFM
+ rc-image 分区写入 signed BMC update capsule
```

而 update capsule 本身则是：

```text
signed update capsule
= sign( signed PFM + PBC + page-packed BMC payload )
```

