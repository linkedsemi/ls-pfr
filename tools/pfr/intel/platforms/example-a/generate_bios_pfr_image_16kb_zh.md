# 说明

本文是 `generate_bios_pfr_image.md` 的中文版本补充，针对 `plta_bios_pfm.json` 的 **1MB 内缩小布局** 变体：

- 分区统一按 **16KB (0x4000)** 边界对齐。
- 总镜像占用控制在 **1MB 以下**。
- `Staging` 与 `Recovery` 大小保持相同。

> 本文对应文件：`plta_bios_pfm.json`

## 缩放与对齐规则

1. 每个分区按 16KB 粒度（`0x4000`）设置。
2. 优先保留原分区语义（静态/动态、是否参与压缩等）。
3. 让 `Staging` 和 `Recovery` 使用同样大小。
4. `exclude-pages` 按新的 `Recovery` 与 `PFM` 区间重新计算（4KB/page）。

## 新分区布局（16KB 对齐）

| 分区 | Offset | Size | 说明 |
|---|---:|---:|---|
| Reserved-1 | `0x000000` | `0x008000` | 静态 |
| Embedded-Firmware-Signature | `0x008000` | `0x004000` | 静态 |
| NVRAM | `0x00c000` | `0x004000` | 动态 |
| NVRAM-Backup | `0x010000` | `0x004000` | 动态 |
| PSP-Data | `0x014000` | `0x01c000` | 动态 |
| OEM-NCB | `0x030000` | `0x004000` | 动态 |
| GPNV | `0x034000` | `0x004000` | 动态 |
| WHEA | `0x038000` | `0x004000` | 动态 |
| FV_MAIN | `0x03c000` | `0x010000` | 静态 |
| FV_BB | `0x04c000` | `0x00c000` | 静态 |
| Staging | `0x058000` | `0x050000` | 动态 |
| Recovery | `0x0a8000` | `0x050000` | 静态 |
| PFM | `0x0f8000` | `0x004000` | 静态 |

总占用到 `0xFC000`（约 1008KB，小于 1MB）。

## exclude-pages 计算结果

`1 page = 4096 bytes (0x1000)`。

- Recovery:
  - start page = `0x0A8000 / 0x1000 = 168`
  - end page = `(0x0A8000 + 0x050000 - 1) / 0x1000 = 247`
- PFM:
  - start page = `0x0F8000 / 0x1000 = 248`
  - end page = `(0x0F8000 + 0x4000 - 1) / 0x1000 = 251`

对应 JSON：

```json
"exclude-pages":[[168, 247], [248, 251]]
```

## 使用注意事项

- 本变体仅修改了 `plta_bios_pfm.json` 的布局参数；若你用 `create_bios_pfr_image.sh`，请同步检查脚本中的：
  - `PFR_IMAGE_SIZE`
  - `PFR_RECOVERY_OFFSET`
  - `PFR_PFM_OFFSET`
- 运行前确认固件与平台实际 flash 布局一致，否则可能导致回填位置错误。
