# Intel 模式固件校验流程说明

本文说明 `CONFIG_INTEL_PFR=y` 时，固件校验在本工程中的调用路径、涉及到的主要文件/函数，以及相关函数指针的初始化位置。

目标是回答 3 个问题：

1. Intel 模式下，固件校验是从哪里开始的。
2. 校验流程中依次调用了哪些文件、哪些函数。
3. `manifest` / `active_image` / `signature_verification` / `pfr_authentication` 这些函数指针是在哪里初始化的。

---

## 1. 总体入口

Intel 模式下，固件校验的主入口在状态机里：

- `pfr_tpm_development/applications/pfr_app/src/AspeedStateMachine/AspeedStateMachine.c`

关键调用链如下：

```text
do_verify()
  -> handle_image_verification()
    -> verify_image()
      -> authentication_image()
        -> pfr_manifest->active_image_base->verify()
          -> pfr_active_verify()
            -> manifest->base->verify()
              -> manifest_verify()
                -> intel_pfr_manifest_verify()
```

对于 recovery / update 场景，则会走：

```text
authentication_image()
  -> pfr_manifest->recovery_base->verify()
    -> recovery_verify()
      -> intel_pfr_recovery_verify()
```

以及：

```text
recover_image()
  -> pfr_manifest->update_fw->base->verify()
    -> firmware_image_verify()
      -> intel_pfr_update_verify()
```

---

## 2. 调用链分层说明

### 2.1 状态机层

文件：

- `pfr_tpm_development/applications/pfr_app/src/AspeedStateMachine/AspeedStateMachine.c`

关键函数：

- `do_verify()`
- `handle_image_verification()`
- `verify_image()`

作用：

- `do_verify()` 是状态机进入“校验阶段”的入口。
- `handle_image_verification()` 根据 reset 类型、是否有 pending update，决定校验 BMC / PCH / AFM / CPLD 哪些镜像。
- `verify_image()` 把 `image`、`operation`（`VERIFY_ACTIVE` / `VERIFY_BACKUP`）封装成 `EVENT_CONTEXT`，然后统一调用 `authentication_image()`。

对应代码关系可概括为：

```text
do_verify
  -> handle_image_verification
     -> verify_image(BMC/PCH/AFM/CPLD, VERIFY_ACTIVE/VERIFY_BACKUP)
        -> authentication_image
```

---

### 2.2 通用 PFR 分发层

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_verification.c`

关键函数：

- `authentication_image()`
- `manifest_verify()`
- `manifest_get_hash()`
- `init_manifest()`
- `init_signature_verification()`

作用：

- `authentication_image()` 先根据事件类型设置 `pfr_manifest->image_type`，再根据 `VERIFY_ACTIVE` / `VERIFY_BACKUP` 分发到：
  - `pfr_manifest->active_image_base->verify()`
  - `pfr_manifest->recovery_base->verify()`
- `manifest_verify()` 是 `manifest->verify` 对应的实现；在 Intel 模式下，它进一步调用 `intel_pfr_manifest_verify()`。
- `manifest_get_hash()` 是 `manifest->get_hash` 对应的实现；底层调用 `get_hash()` 去对 flash 上指定区域做摘要。
- `init_manifest()` / `init_signature_verification()` 负责初始化通用函数指针。

---

### 2.3 Intel 活动镜像校验层

文件：

- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_authentication.c`

关键函数：

- `pfr_active_verify()`

作用：

- 根据 `manifest->image_type` 确定当前校验的是 BMC / PCH / AFM / CPLD。
- 设置 `manifest->address` 到当前 active PFM / active capsule 的地址。
- 调用：
  - `manifest->base->verify()` 去做认证头与内容校验
  - `pfm_spi_region_verification()` 去做 PFM 中各 SPI region 的 hash 校验

也就是说，**active 镜像校验的主逻辑入口**是：

```text
authentication_image()
  -> active_image_base->verify()
    -> pfr_active_verify()
```

---

### 2.4 Intel manifest 校验层

文件：

- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_verification.c`

关键函数：

- `manifest_verify() -> intel_pfr_manifest_verify()`
- `intel_block1_verify()`
- `intel_block1_csk_block0_entry_verify()`
- `intel_block1_block0_entry_verify()`
- `intel_block0_verify()`

作用：

- `intel_pfr_manifest_verify()` 是 Intel 模式下认证头校验的核心入口。
- 它内部会按顺序完成：
  1. `Block1` 校验
  2. `Block0` 校验
  3. 对 PFM / capsule 的受保护内容进行 hash 校验

其中：

- `intel_block1_verify()`
  - 校验 `Block1` tag
  - 调用 `verify_root_key_entry()` 校验 Root Entry
  - 继续调用：
    - `intel_block1_csk_block0_entry_verify()`，或者
    - `intel_block1_block0_entry_verify()`
- `intel_block1_csk_block0_entry_verify()`
  - 用 Root 公钥验证 CSK Entry
  - 再用 CSK 公钥验证 Block0 Entry
- `intel_block1_block0_entry_verify()`
  - 在 key cancellation 等场景下，直接用当前公钥去验证 Block0 Entry
- `intel_block0_verify()`
  - 读取 `PcLength`
  - 计算 Protected Content hash
  - 与 `Block0` 中存储的 `Sha256Pc` / `Sha384Pc` 比较

---

### 2.5 Root Key Hash 校验层

文件：

- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_provision.c`

关键函数：

- `verify_root_key_entry()`
- `verify_root_key_hash()`

作用：

- `verify_root_key_entry()` 是 `intel_block1_verify()` 内部调用的根信任检查。
- 它负责：
  - 检查 Root Entry tag / curve / permission / key id
  - 将 Root 公钥与 UFM 里 provision 的 root key hash 比较

这一步决定了后续 `CSK Entry` 与 `Block0 Entry` 的验签是否可信。

---

### 2.6 PFM region 校验层

文件：

- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_pfm_manifest.c`

关键函数：

- `pfm_spi_region_verification()`
- `spi_region_hash_verification()`
- `get_spi_region_hash()`

作用：

- 在 `manifest` 级签名校验通过后，再遍历 PFM body 中定义的 SPI region。
- 对每个声明了 `SHA256HashPresent` / `SHA384HashPresent` 的 region：
  - 重新计算对应 flash 区间的 hash
  - 与 PFM 中保存的 hash 进行比较

这一步是“PFM 内容正确”之后，对实际固件区域（如 `fit-image-a`）做的二次验证。

---

### 2.7 Recovery / Update 校验层

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_recovery.c`
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_recovery.c`
- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_update.c`
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_update.c`

关键函数：

- `recovery_verify() -> intel_pfr_recovery_verify()`
- `firmware_image_verify() -> intel_pfr_update_verify()`

作用：

- recovery 镜像验证通过 `recovery_base->verify()` 分发到 Intel recovery 实现。
- staging/update 镜像验证通过 `update_fw->base->verify()` 分发到 Intel update 实现。

---

## 3. 函数指针初始化在哪里

### 3.1 全局对象在哪里定义

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_common.c`

这里定义了全局对象：

- `struct pfr_manifest pfr_manifest`
- `struct active_image pfr_active_image`
- `struct signature_verification pfr_verification`
- `struct pfr_signature_verification verification`
- `struct manifest manifest_base`
- `struct recovery_image recovery_base`
- `struct firmware_image update_base`
- `struct pfr_authentication pfr_authentication`
- `struct pfr_hash pfr_hash`

这些对象通过 `get_pfr_manifest()`、`get_active_image()` 等 getter 被其它模块使用。

---

### 3.2 初始化入口在哪里

文件：

- `pfr_tpm_development/applications/pfr_app/src/manifestProcessor/manifestProcessor.c`
- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_common.c`

主初始化入口：

```text
initializeManifestProcessor()
  -> init_pfr_bases()
```

其中 `init_pfr_bases()` 做了所有关键对象的装配与函数指针初始化。

---

### 3.3 `init_pfr_bases()` 做了什么

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_common.c`

关键逻辑：

1. 初始化 keystore
2. 初始化 signature wrapper
3. 初始化 firmware_image wrapper
4. 初始化 `pfr_manifest`
5. 在 Intel 模式下，初始化 `pfr_authentication`

也就是：

```text
init_pfr_bases()
  -> init_pfr_keystore()
  -> init_pfr_signature()
  -> init_pfr_firmware_image()
  -> init_pfr_manifest()
  -> init_pfr_authentication()    // Intel 模式
```

---

### 3.4 通用函数指针初始化

#### `manifest` 函数指针

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_verification.c`

在 `init_manifest()` 中初始化：

- `manifest->verify = manifest_verify`
- `manifest->get_hash = manifest_get_hash`
- `manifest->get_signature = manifest_get_signature`
- 以及 `get_id` / `get_platform_id` / `is_empty`

#### `signature_verification` 函数指针

同文件中 `init_signature_verification()`：

- `signature_verification->verify_signature = verify_signature`

#### `active_image` 函数指针

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_common.c`

在 `init_active_image()` 中初始化：

- `active_image->verify = pfr_active_verify`

#### `recovery_image` 函数指针

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_recovery.c`

在 `init_recovery_manifest()` 中初始化：

- `image->verify = recovery_verify`

#### `firmware_image` 函数指针

文件：

- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_update.c`

在 `init_update_fw_manifest()` 中初始化：

- `fw->verify = firmware_image_verify`

---

### 3.5 Intel 专用 `pfr_authentication` 函数指针初始化

文件：

- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_verification.c`

在 `init_pfr_authentication()` 中初始化：

- `validate_pctye = validate_pc_type`
- `validate_kc = validate_key_cancellation_flag`
- `block1_verify = intel_block1_verify`
- `block1_csk_block0_entry_verify = intel_block1_csk_block0_entry_verify`
- `block1_block0_entry_verify = intel_block1_block0_entry_verify`
- `block0_verify = intel_block0_verify`

以及按功能开关可选初始化：

- `fvms_verify`
- `fvm_verify`
- `cfms_verify`
- `online_update_cap_verify`

因此，Intel 模式下认证头验证的真正实现，最终都挂在：

- `pfr_manifest->pfr_authentication->...`

下面。

---

## 4. Intel 模式固件校验流程图

### 4.1 总体调用流程

```mermaid
flowchart TD
    A[AspeedStateMachine.c: do_verify] --> B[AspeedStateMachine.c: handle_image_verification]
    B --> C[AspeedStateMachine.c: verify_image]
    C --> D[pfr_verification.c: authentication_image]

    D --> E{operation}
    E -->|VERIFY_ACTIVE| F[active_image->verify]
    E -->|VERIFY_BACKUP| G[recovery_base->verify]

    F --> H[intel_pfr_authentication.c: pfr_active_verify]
    G --> I[pfr_recovery.c: recovery_verify]
    I --> J[intel_pfr_recovery.c: intel_pfr_recovery_verify]

    H --> K[manifest->verify]
    K --> L[pfr_verification.c: manifest_verify]
    L --> M[intel_pfr_verification.c: intel_pfr_manifest_verify]

    M --> N[pfr_authentication->block1_verify]
    M --> O[pfr_authentication->block0_verify]
    H --> P[intel_pfr_pfm_manifest.c: pfm_spi_region_verification]
```

### 4.2 函数指针初始化关系图

```mermaid
flowchart TD
    A[manifestProcessor.c: initializeManifestProcessor] --> B[pfr_common.c: init_pfr_bases]

    B --> C[pfr_verification.c: init_manifest]
    B --> D[pfr_verification.c: init_signature_verification]
    B --> E[pfr_common.c: init_active_image]
    B --> F[pfr_recovery.c: init_recovery_manifest]
    B --> G[pfr_update.c: init_update_fw_manifest]
    B --> H[intel_pfr_verification.c: init_pfr_authentication]

    C --> C1[manifest->verify = manifest_verify]
    C --> C2[manifest->get_hash = manifest_get_hash]

    D --> D1[verification->verify_signature = verify_signature]

    E --> E1[active_image->verify = pfr_active_verify]

    F --> F1[recovery_image->verify = recovery_verify]

    G --> G1[firmware_image->verify = firmware_image_verify]

    H --> H1[block1_verify = intel_block1_verify]
    H --> H2[block1_csk_block0_entry_verify = intel_block1_csk_block0_entry_verify]
    H --> H3[block1_block0_entry_verify = intel_block1_block0_entry_verify]
    H --> H4[block0_verify = intel_block0_verify]
```

### 4.3 Intel PFM 校验细化流程

```mermaid
flowchart TD
    A[pfr_active_verify] --> B[manifest->base->verify]
    B --> C[manifest_verify]
    C --> D[intel_pfr_manifest_verify]

    D --> E[intel_block1_verify]
    E --> F[intel_pfr_provision.c: verify_root_key_entry]
    E --> G[intel_block1_csk_block0_entry_verify]
    G --> H[Root 公钥验证 CSK Entry]
    G --> I[CSK 公钥验证 Block0 Entry]

    D --> J[intel_block0_verify]
    J --> K[manifest->base->get_hash]
    K --> L[pfr_util.c: get_hash]
    L --> M[flash_hash_contents]
    M --> N[比较 Block0 中的 PC hash]

    A --> O[pfm_spi_region_verification]
    O --> P[spi_region_hash_verification]
    P --> Q[重新计算 fit-image-a 等 region hash]
    Q --> R[与 PFM 中保存的 region hash 比较]
```

---

## 5. 最值得关注的几个文件

如果你只想快速抓主线，优先看这几个文件：

- `pfr_tpm_development/applications/pfr_app/src/AspeedStateMachine/AspeedStateMachine.c`
  - 状态机如何触发校验
- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_verification.c`
  - 通用分发层
- `pfr_tpm_development/applications/pfr_app/src/pfr/pfr_common.c`
  - 全局对象与函数指针初始化
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_authentication.c`
  - active 镜像校验入口
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_verification.c`
  - Block1 / Block0 / manifest 核心校验逻辑
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_provision.c`
  - Root key hash 验证
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_pfm_manifest.c`
  - PFM body 里的 SPI region hash 校验

---

## 6. 一句话总结

Intel 模式下，固件校验可以概括为：

```text
状态机触发
-> authentication_image 分发
-> active/recovery/update 对应 verify 函数
-> manifest 验证
-> Block1 验证 Root/CSK/Block0 签名链
-> Block0 验证 Protected Content hash
-> PFM 再验证各 SPI region hash
```

而这些调用最终能串起来，依赖于 `initializeManifestProcessor() -> init_pfr_bases()` 把各层函数指针全部初始化好。
