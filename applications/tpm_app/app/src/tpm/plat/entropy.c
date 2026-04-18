#include <twpm/platform.h>
// #include <zephyr/random/rand32.h>
#include <zephyr/random/random.h>
#include <zephyr/drivers/entropy.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(rng);

/**
 * @brief Fills destination buffer with random data.
 *
 * @param entropy destination buffer
 * @param amount destination buffer size
 *
 * @retval amount of bytes filled on success
 * @retval -1 on error. Note: according from doc from Platform_fp.h header,
 *         error is sticky which suggest platform should keep track of error.
 *         ms-tpm already handles this internally so we don't have to.
 */
#if 0
int32_t _plat__GetEntropy(unsigned char *entropy, uint32_t amount)
{
#if !defined(CONFIG_TWPM_USE_UNSAFE_RNG)
	int ret = sys_csrand_get(entropy, amount);
	if (ret < 0) {
		LOG_ERR("RNG failed\n");
		return -1;
	}
#else
	sys_rand_get(entropy, amount);
#endif

	return amount;
}
#else
// int32_t _plat__GetEntropy(unsigned char *entropy, uint32_t amount)
// {
// #if !defined(CONFIG_TWPM_USE_UNSAFE_RNG)
// 	if (amount == 0) {
// 		/* TPM self-test uses amount==0 as an availability probe. Avoid
// 		 * touching the HW RNG here because repeated probe accesses can
// 		 * fault on this platform.
// 		 */
// 		return 0;
// 	} else {
// 		int ret = sys_csrand_get(entropy, amount);
// 		if (ret < 0) {
// 			LOG_ERR("RNG failed\n");
// 			return -1;
// 		}
// 	}

// #else
// 	sys_rand_get(entropy, amount);
// #endif

// 	return amount;
// }
int32_t _plat__GetEntropy(unsigned char *entropy, uint32_t amount)
{
	/* TPM 规范：amount == 0 时只是检查 RNG 是否可用，不需要真正返回数据 */
	if (amount == 0) {
		/* 这里读 1 字节做一次真正的检查 */
	#if !defined(CONFIG_TWPM_USE_UNSAFE_RNG)
		uint8_t dummy;
		int ret = sys_csrand_get(&dummy, 1);
		if (ret < 0) {
			LOG_ERR("RNG self-test failed\n");
			return -1;
		}else{
			LOG_INF("RNG self-test data: %d\n", dummy);
		}
	#endif
		return 0;  /* 表示 RNG 正常 */
	}

	if (entropy == NULL) {
		LOG_ERR("RNG: NULL buffer with non-zero length");
		return -1;
	}

	#if !defined(CONFIG_TWPM_USE_UNSAFE_RNG)
	int ret = sys_csrand_get(entropy, amount);
	if (ret < 0) {
		LOG_ERR("RNG failed\n");
		return -1;
	}
	#else
	sys_rand_get(entropy, amount);
	#endif

	return amount;
}
#endif