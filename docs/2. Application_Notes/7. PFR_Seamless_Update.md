# Seamless Update（精简版）

## 1. 文档目标

这份文档只回答三个问题：

- 无缝升级如何进入状态机
- Update 阶段做了什么
- Verify 阶段如何收尾并回到 `RUNTIME`

适用范围：当前实现仅支持 **PCH seamless update**（需使能 `CONFIG_SEAMLESS_UPDATE`）。

---

## 2. 总体流程（状态机视角）

```mermaid
flowchart TD
    A[RUNTIME] -->|UPDATE_INTENT_2_REQUESTED + SeamlessUpdate| B[SEAMLESS_UPDATE]
    B -->|SEAMLESS_UPDATE_DONE| C[SEAMLESS_VERIFY]
    B -->|SEAMLESS_UPDATE_FAILED| A
    C -->|SEAMLESS_VERIFY_DONE| A
    C -->|SEAMLESS_VERIFY_FAILED| A
```

关键点：

- 入口事件：`UPDATE_INTENT_2_REQUESTED`
- 入口条件：`bit8[1]` 含 `SeamlessUpdate`
- 最终状态：无论 Verify 成功或失败，都会回到 `RUNTIME`

---

## 3. Update 阶段（`do_seamless_update`）

`do_seamless_update()` 是入口壳函数，核心逻辑在：

- `handle_seamless_update_requested()`
- `perform_seamless_update()`

```mermaid
flowchart TD
    A[do_seamless_update] --> B[handle_seamless_update_requested]
    G19[更新主流程结束并进入统一收尾]
    B --> C{来源}
    C -->|PchUpdateIntent2| D[解析 intent2]
    C -->|BmcUpdateIntent2| E[解析 intent2 + BmcToPchStatus=1]
    D --> F{包含 SeamlessUpdate?}
    E --> F
    F -->|否| X[SEAMLESS_UPDATE_FAILED]
    F -->|是| G[perform_seamless_update PCH_TYPE]

    G --> G1{image_type == PCH_TYPE?}
    G1 -->|否| GX[Failure]
    G1 -->|是| G2[读取 PCH staging/PFM 偏移并初始化 manifest]
    G2 --> G3[切 PCH SPI MUX -> ROT]
    G3 --> G4{BmcToPchStatus == 1?}

    G4 -->|是| G5[清 BmcToPchStatus 并写回 UFM]
    G5 --> G6[读取 BMC staging 偏移并切 BMC SPI MUX -> ROT]
    G6 --> G7{capsule == KEY_CANCELLATION?}
    G7 -->|是| G8[linkedsemi_rot_update]
    G7 -->|否| G9[pfr_staging_pch_staging 复制到 PCH staging]
    G8 --> G19
    G9 --> G10[释放 BMC SPI MUX]
    G10 --> G11[继续 PCH staging verify]

    G4 -->|否| G12{capsule == KEY_CANCELLATION?}
    G12 -->|是| G13[linkedsemi_rot_update]
    G12 -->|否| G11

    G11 --> G14[Staging verify]
    G14 --> G15{verify 成功?}
    G15 -->|否| GX
    G15 -->|是| G16[decompress_fv_capsule]
    G16 --> G17{BmcIntent2 含 SeamlessUpdateAck?}
    G17 -->|是| G18[启动 30s BMC timer: 等待 BMC 清 ACK, 超时触发保护动作(可能 BMC reset)]
    G17 -->|否| G19
    G18 --> G19
    G13 --> G19
    G19 --> GR[释放 PCH SPI MUX]
    GX --> GR
    GR --> H{返回值}
    H -->|Success| I[SEAMLESS_UPDATE_DONE]
    H -->|Failure| X
```

图中 `G19` 的含义：**`perform_seamless_update()` 的业务步骤已执行完成，进入统一收尾路径（释放 SPI MUX 并返回状态）**，不是一个新的功能步骤。

### Update 的执行步骤（按顺序）

1. 解析 `intent2`，确认目标为 `SeamlessUpdate`。  
2. 设置平台状态并进入 `perform_seamless_update(PCH_TYPE, ...)`。  
3. 切换 PCH SPI MUX 到 ROT。  
4. 处理可选分支：`BmcToPchStatus == 1` 时，先走 BMC staging -> PCH staging 转运逻辑。  
5. 对 staging capsule 做签名/结构校验（verify）。  
6. 校验通过后执行 `decompress_fv_capsule()`，将内容解包更新到目标区域。  
7. 根据结果发送 `SEAMLESS_UPDATE_DONE` 或 `SEAMLESS_UPDATE_FAILED`。  
8. 若 ACK 位未清，启动 30s 保护计时（Mailbox 侧清 ACK 后会停表）。

---

## 4. Verify 阶段（`do_seamless_verify`）

`do_seamless_verify()` 同样是入口壳函数，核心逻辑在 `handle_seamless_update_verification()`。

```mermaid
flowchart TD
    A[do_seamless_verify] --> B[构造 PCH VERIFY_ACTIVE 上下文]
    B --> C[切 PCH SPI MUX 到 ROT]
    C --> D[authentication_image]
    D --> E{认证成功?}
    E -->|是| F[apply_pfm_protection + SEAMLESS_VERIFY_DONE]
    E -->|否| G[LogUpdateFailure + SEAMLESS_VERIFY_FAILED]
    F --> H[切回 BMC/PCH MUX]
    G --> H
    H --> I[RUNTIME]
```

### Verify 的执行步骤（按顺序）

1. 固定验证对象为 PCH active 区。  
2. 切 SPI MUX 到 ROT，执行 `authentication_image()`。  
3. 成功：应用 PFM 保护并发送 `SEAMLESS_VERIFY_DONE`。  
4. 失败：记录 `SEAMLESS_AUTH_FAILED_AFTER_UPDATE` 并发送 `SEAMLESS_VERIFY_FAILED`。  
5. 恢复 SPI MUX，状态机回到 `RUNTIME`。

---

## 5. 关键判定条件（最常用）

- **能否进入无缝升级**：事件为 `UPDATE_INTENT_2_REQUESTED` 且含 `SeamlessUpdate` 位。  
- **是否真正执行 Update**：`update_region & SeamlessUpdate` 成立。  
- **是否支持该镜像类型**：`perform_seamless_update` 仅接受 `PCH_TYPE`。  
- **是否走转运分支**：`BmcToPchStatus == 1`。  
- **是否进入解包写入**：staging verify 必须成功。  
- **Verify 成功条件**：`authentication_image(...) == 0`。

---

## 6. 建议观察日志（定位问题最有效）

Update 重点日志：

- `Staging Area verification`
- `Decompressing seamless capsule`
- `Seamless update completed`

Verify 重点日志：

- `authentication_image host active return x`
- `Applying PCH SPI Region protection`
- `SEAMLESS_AUTH_FAILED_AFTER_UPDATE`

如果失败，优先检查：

- `BmcToPchStatus` 置位/清位是否正确
- staging 偏移配置是否正确（PCH/BMC）
- capsule 类型是否符合预期
- 异常路径是否正确恢复 SPI MUX

