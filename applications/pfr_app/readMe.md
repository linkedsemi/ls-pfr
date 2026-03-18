# PFR App 编译说明

本文档说明在本地构建 PFR 应用前需要完成的配置与修改。

---

## 1. 下载依赖仓库

将以下仓库克隆到 `**modules/lib**` 目录下：

- **仓库地址**：[http://10.10.20.8:8000/sw/solutions/pfr_tpm_development](http://10.10.20.8:8000/sw/solutions/pfr_tpm_development)

```bash
# 示例：在 modules/lib 下执行
git clone http://10.10.20.8:8000/sw/solutions/pfr_tpm_development
```

---

## 2. 添加 PFR 日志头文件

为避免编译时出现 `DEV_ERR` 等未定义错误，需在以下路径新增头文件：

- **路径**：`modules/lib/pfr_tpm/include/`
- **文件名**：`pfr_tpm_dev_log.h`

请在该目录下创建上述头文件，并定义 `DEV_ERR` 等所需宏。

```cpp
#ifndef PFR_TPM_DEV_LOG_H_
#define PFR_TPM_DEV_LOG_H_

#ifndef DEV_DBG
#define DEV_DBG(dev, fmt, ...)  LOG_DBG("%s: " fmt, (dev)->name, ##__VA_ARGS__)
#endif
#ifndef DEV_ERR
#define DEV_ERR(dev, fmt, ...)  LOG_ERR("%s: " fmt, (dev)->name, ##__VA_ARGS__)
#endif
#ifndef DEV_WRN
#define DEV_WRN(dev, fmt, ...)  LOG_WRN("%s: " fmt, (dev)->name, ##__VA_ARGS__)
#endif
#ifndef DEV_INF
#define DEV_INF(dev, fmt, ...)  LOG_INF("%s: " fmt, (dev)->name, ##__VA_ARGS__)
#endif

#endif /* PFR_TPM_DEV_LOG_H_ */

```

---

## 3. 修改 Zephyr Flash 驱动头文件

在 `**zephyr/include/zephyr/drivers/flash.h**` 中增加以下接口声明与内联实现：

**声明：**

```c
__syscall size_t flash_get_flash_size(const struct device *dev);
```

**内联实现：**

```c
static inline size_t z_impl_flash_get_flash_size(const struct device *dev)
{
	const struct flash_driver_api *api =
		(const struct flash_driver_api *)dev->api;

	return api->get_parameters(dev)->flash_size;
}
```

删除文件中，关于flash_copy的内联定义:
__syscall int flash_copy(const struct device *src_dev, off_t src_offset,
			 const struct device *dst_dev, off_t dst_offset, off_t size, uint8_t *buf,
			 size_t buf_size);

同时删除zephyr/drivers/flash/flash_util.c 路径下,syscalls的z_vrfy_flash_copy的调用：

```c
int z_vrfy_flash_copy(const struct device *src_dev, off_t src_offset, const struct device *dst_dev,
		      off_t dst_offset, off_t size, uint8_t *buf, size_t buf_size)
{
	K_OOPS(K_SYSCALL_MEMORY_WRITE(buf, buf_size));
	return z_impl_flash_copy(src_dev, src_offset, dst_dev, dst_offset, size, buf, buf_size);
}
#include <zephyr/syscalls/flash_copy_mrsh.c>
```

---

1. otbn部分的适配。

4.1 zephyr/drivers/crypto/CMakeLists.txt 这个路径下，取消宏定义注释otbn部分的宏注释

```cmake
zephyr_library_sources_ifdef(CONFIG_CRYPTO_LINKEDSEMI_OTBN	crypto_linkedsemi_otbn.c)
zephyr_library_sources_ifdef(CONFIG_CRYPTO_LINKEDSEMI_OTBN_SM2	crypto_linkedsemi_otbn_sm2.c)
zephyr_library_sources_ifdef(CONFIG_CRYPTO_LINKEDSEMI_OTBN_ECC_P256	crypto_linkedsemi_otbn_ecc_p256.c)
zephyr_library_sources_ifdef(CONFIG_CRYPTO_LINKEDSEMI_OTBN_ECC_P384	crypto_linkedsemi_otbn_ecc_p384.c)
```

4.2 zephyr/include/zephyr/crypto/crypto_linkedsemi_otbn.h 这个路径下，把原本注释的头文件，全部取消。

4.3 修改这个路径modules/hal/linkedsemi/hal_driver/api/ls_hal_otbn.h 下的ls_otbn_fireware_t枚举，增加LS_HAL_的前缀

```cpp
typedef enum{
    LS_HAL_OTBN_UNUSED = 0,
    LS_HAL_OTBN_SHA256,
    LS_HAL_OTBN_SHA384,
    LS_HAL_OTBN_SHA512,
    LS_HAL_OTBN_SM3,
    LS_HAL_OTBN_ECDSA_P256,
    LS_HAL_OTBN_ECDSA_P384,
    LS_HAL_OTBN_SM2,
}ls_otbn_fireware_t;
```

modules/hal/linkedsemi/hal_driver/src/otbn/ls_otbn_ecc.c 这个路径下，用到这个枚举的，同步修改，增加LS_HAL_的前缀

1. 加密驱动的适配

5.1 路径zephyr/drivers/crypto/crypto_linkedsemi_sha512.h 的宏定义重新定义，并且增加头文件

```cpp
#include <zephyr/kernel.h>
#include <zephyr/crypto/crypto.h>
#define SHA512_LINKEDSEMI_HASH_CAPS   (CAP_RAW_KEY | CAP_SEPARATE_IO_BUFS | CAP_SYNC_OPS)
```

5.2 路径zephyr/drivers/crypto/crypto_linkedsemi_sha256.h 的宏定义重新定义，并且增加头文件

```cpp
#include <zephyr/kernel.h>
#include <zephyr/crypto/crypto.h>
#define SHA256_LINKEDSEMI_HASH_CAPS   (CAP_RAW_KEY | CAP_SEPARATE_IO_BUFS | CAP_SYNC_OPS)
```
