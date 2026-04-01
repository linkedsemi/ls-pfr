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
