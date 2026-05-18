/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdbool.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/spi_nor.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <zephyr/drivers/gpio.h>
#include "gpio_aspeed.h"
#include "HAL_def.h"
#include "platform/platform_gpio_ctrl.h"
#include "zephyr/logging/log_core.h"
#include <spi_filter.h>

/*
 * Board devicetree may provide either linkedsemi or aspeed compatible for the
 * PFR GPIO common node. Select the first "okay" node we can find.
 */
#if DT_HAS_COMPAT_STATUS_OKAY(linkedsemi_pfr_gpio_common)
#define PFR_GPIO_COMMON_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(linkedsemi_pfr_gpio_common)
#elif DT_HAS_COMPAT_STATUS_OKAY(linkedsemi_pfr_gpio_common)
#define PFR_GPIO_COMMON_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(linkedsemi_pfr_gpio_common)
#else
#error "no correct pfr gpio device (need linkedsemi_pfr_gpio_common or linkedsemi_pfr_gpio_common)"
#endif

LOG_MODULE_REGISTER(gpio_aspeed, LOG_LEVEL_INF);
static bool first_time_boot = true;

static int set_master_pair_active_low(const struct gpio_dt_spec *active_cs,
				      const struct gpio_dt_spec *inactive_cs)
{
	int ret;

	ret = gpio_pin_configure_dt(active_cs, GPIO_OUTPUT_ACTIVE);
	if (ret) {
		LOG_ERR("Failed to configure active CS pin %s:%u, ret=%d",
			active_cs->port->name, active_cs->pin, ret);
		return ret;
	}

	ret = gpio_pin_configure_dt(inactive_cs, GPIO_OUTPUT_INACTIVE);
	if (ret) {
		LOG_ERR("Failed to configure inactive CS pin %s:%u, ret=%d",
			inactive_cs->port->name, inactive_cs->pin, ret);
		return ret;
	}

	return 0;
}

static int select_master_cs_by_monitor(const char *dev_name)
{
	const char *peer_name = NULL;
	const struct device *dev = NULL;
	const struct device *peer_dev = NULL;
	const struct gpio_dt_spec *active_cs = NULL;
	const struct gpio_dt_spec *inactive_cs = NULL;

	if (!strcmp(dev_name, BMC_SPI_MONITOR)) {
		peer_name = BMC_SPI_MONITOR_2;
	} else if (!strcmp(dev_name, BMC_SPI_MONITOR_2)) {
		peer_name = BMC_SPI_MONITOR;
	} else if (!strcmp(dev_name, PCH_SPI_MONITOR)) {
		peer_name = PCH_SPI_MONITOR_2;
	} else if (!strcmp(dev_name, PCH_SPI_MONITOR_2)) {
		peer_name = PCH_SPI_MONITOR;
	} else {
		return 0;
	}

	dev = device_get_binding(dev_name);
	peer_dev = device_get_binding(peer_name);
	if ((dev == NULL) || (peer_dev == NULL)) {
		LOG_ERR("Failed to bind monitor device %s or %s", dev_name, peer_name);
		return -ENODEV;
	}

	active_cs = spif_spi_cs(dev);
	inactive_cs = spif_spi_cs(peer_dev);
	if ((active_cs == NULL) || (inactive_cs == NULL)) {
		LOG_ERR("Failed to get CS GPIO spec for %s or %s", dev_name, peer_name);
		return -EINVAL;
	}

	if (!device_is_ready(active_cs->port) || !device_is_ready(inactive_cs->port)) {
		LOG_ERR("GPIO controller not ready for %s or %s", dev_name, peer_name);
		return -ENODEV;
	}

	return set_master_pair_active_low(active_cs, inactive_cs);
}

struct aspeed_spim_config {
	mm_reg_t ctrl_base;
	uint32_t irq_num;
	uint32_t irq_priority;
	uint32_t ctrl_idx;
	uint32_t ext_mux_sel_default;
	bool extra_clk_en;
	bool force_rel_flash_rst;
	const struct device *parent;
	const struct gpio_dt_spec *ext_mux_sel_gpios;
	uint32_t ext_mux_sel_gpio_num;
	uint32_t ext_mux_sel_delay_us;
	const struct pinctrl_dev_config *pcfg;
};

static void bmc_srst_enable_ctrl(bool enable)
{
	int ret;
	const struct gpio_dt_spec srst_gpio =
		GPIO_DT_SPEC_GET_BY_IDX(PFR_GPIO_COMMON_NODE,
						bmc_srst_ctrl_out_gpios, 0);

	if (enable) {
		LOG_INF("[PFR->BMC] BMC_SRST Assert[%s %d]", srst_gpio.port->name, srst_gpio.pin);
		gpio_pin_set(srst_gpio.port, srst_gpio.pin, 0);
	} else {
		LOG_INF("[PFR->BMC] BMC_SRST De-assert[%s %d]", srst_gpio.port->name, srst_gpio.pin);
		gpio_pin_set(srst_gpio.port, srst_gpio.pin, 1);
	}

	ret = gpio_pin_configure_dt(&srst_gpio, GPIO_OUTPUT);
	if (ret)
		return;

	k_busy_wait(10000); /* 10ms */
}

static void bmc_extrst_enable_ctrl(bool enable)
{
	int ret;
	const struct gpio_dt_spec extrst_gpio =
		GPIO_DT_SPEC_GET_BY_IDX(PFR_GPIO_COMMON_NODE,
						bmc_extrst_ctrl_out_gpios, 0);

	if (enable) {
		LOG_INF("[PFR->BMC] BMC_EXTRST Assert[%s %d]", extrst_gpio.port->name, extrst_gpio.pin);
		gpio_pin_set(extrst_gpio.port, extrst_gpio.pin, 0);
	} else {
		LOG_INF("[PFR->BMC] BMC_EXTRST De-assert[%s %d]", extrst_gpio.port->name, extrst_gpio.pin);
		gpio_pin_set(extrst_gpio.port, extrst_gpio.pin, 1);
	}

	ret = gpio_pin_configure_dt(&extrst_gpio, GPIO_OUTPUT);
	if (ret)
		return;

	k_busy_wait(10000); /* 10ms */
}

int BMCBootHold(void)
{
	const struct device *flash_dev = NULL;

	/* Hold BMC Reset */
	bmc_extrst_enable_ctrl(true);
	// Only pull-up/down SRST in first bootup. Pull-up/down this pin in runtime will affect host
	// VGA function.
	if (first_time_boot)
		bmc_srst_enable_ctrl(true);
	/* config spi monitor as master mode */
	switch_spim_mux(BMC_SPI_MONITOR, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi1@0");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
		uint32_t flash_size = flash_get_flash_size(flash_dev);
		if (flash_size == 0) {
			LOG_ERR("Failed to get flash size");
			return -1;
		}
		LOG_INF("flash size: %d", flash_size);
	} else {
		LOG_ERR("Failed to bind spi1@0");
	}
#if defined(CONFIG_BMC_DUAL_FLASH)
	/* config spi monitor as master mode */
	switch_spim_mux(BMC_SPI_MONITOR_2, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi1@1");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi1@1");
	}
#endif
	LOG_INF("hold BMC");
	return 0;
}

int PCHBootHold(void)
{
	const struct device *flash_dev = NULL;
	const struct platform_gpio_ctrl_ops *gpio_ops = get_platform_gpio_ctrl_ops();

	if (gpio_ops->pch_hold) {
		gpio_ops->pch_hold();
	} else {
		LOG_ERR("Failed to hold PCH");
		return -1;
	}

	/* config spi monitor as master mode */
	switch_spim_mux(PCH_SPI_MONITOR, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi2@0");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi2@0");
	}

#if defined(CONFIG_CPU_DUAL_FLASH)
	/* config spi monitor as master mode */
	switch_spim_mux(PCH_SPI_MONITOR_2, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi2@1");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi2@1");
	}
#endif
	LOG_INF("hold PCH");
	return 0;
}

int BMCBootRelease(void)
{
	const struct device *dev_m = NULL;
	const struct device *flash_dev = NULL;

	switch_spim_mux(BMC_SPI_MONITOR, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi1@0");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi1@0");
	}

	dev_m = device_get_binding(BMC_SPI_MONITOR);
	/* config spi monitor as monitor mode */
	switch_spim_mux(BMC_SPI_MONITOR, SPIM_EXT_MUX_BMC_PCH);
#if defined(CONFIG_BMC_DUAL_FLASH)
	switch_spim_mux(BMC_SPI_MONITOR_2, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi1@1");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi1@1");
	}

	dev_m = device_get_binding(BMC_SPI_MONITOR_2);
	/* config spi monitor as monitor mode */
	switch_spim_mux(BMC_SPI_MONITOR_2, SPIM_EXT_MUX_BMC_PCH);
#endif
	if (first_time_boot) {
		bmc_srst_enable_ctrl(false);
		first_time_boot = false;
	}

	bmc_extrst_enable_ctrl(false);
	LOG_INF("release BMC");

	return 0;
}

int PCHBootRelease(void)
{
	const struct device *dev_m = NULL;
	const struct device *flash_dev = NULL;
	const struct platform_gpio_ctrl_ops *gpio_ops = get_platform_gpio_ctrl_ops();

	switch_spim_mux(PCH_SPI_MONITOR, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi2@0");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi2@0");
	}

	dev_m = device_get_binding(PCH_SPI_MONITOR);
	/* config spi monitor as monitor mode */
	switch_spim_mux(PCH_SPI_MONITOR, SPIM_EXT_MUX_BMC_PCH);

#if defined(CONFIG_CPU_DUAL_FLASH)
	switch_spim_mux(PCH_SPI_MONITOR_2, SPIM_EXT_MUX_ROT);
	flash_dev = device_get_binding("spi2@1");
	if (flash_dev) {
		spi_nor_re_init(flash_dev);
		spi_nor_rst_by_cmd(flash_dev);
	} else {
		LOG_ERR("Failed to bind spi2@1");
	}

	dev_m = device_get_binding(PCH_SPI_MONITOR_2);
	/* config spi monitor as monitor mode */
	switch_spim_mux(PCH_SPI_MONITOR_2, SPIM_EXT_MUX_BMC_PCH);
#endif

	if (gpio_ops->pch_release) {
		gpio_ops->pch_release();
		LOG_INF("release PCH");
	} else {
		LOG_ERR("Failed to release PCH");
		return -1;
	}
	return 0;
}

void RTCRSTControl(bool assert)
{
	const struct platform_gpio_ctrl_ops *gpio_ops = get_platform_gpio_ctrl_ops();
	if (gpio_ops->rst_rtcrst) {
		gpio_ops->rst_rtcrst(assert);
	} else {
		LOG_WRN("RTC Reset callback is not registered");
		return;
	}
}

void RSTPlatformReset(bool assert)
{
	const struct platform_gpio_ctrl_ops *gpio_ops = get_platform_gpio_ctrl_ops();
	if (gpio_ops->rst_pltrst) {
		gpio_ops->rst_pltrst(assert);
	} else {
		LOG_WRN("RST Platform Reset callback is not registered");
		return;
	}
}

#if defined(CONFIG_PFR_MCTP_I3C)
int i3c_mng_mux_owner = I3C_MNG_OWNER_BMC;
void switch_i3c_mng_owner(int owner)
{
	const struct platform_gpio_ctrl_ops *gpio_ops = get_platform_gpio_ctrl_ops();
	if (gpio_ops->i3c_mng_switch) {
		gpio_ops->i3c_mng_switch(owner);
	} else {
		LOG_WRN("I3C MNG switch callback is not registered");
		return;
	}
}

int get_i3c_mng_owner(void)
{
	return i3c_mng_mux_owner;
}
#endif

int switch_spim_mux(const char *dev_name, enum spim_ext_mux_sel mux_sel)
{
	UNUSED(mux_sel);

	const struct device *dev = device_get_binding(dev_name);
	if (dev == NULL) {
		LOG_ERR("Failed to bind %s", dev_name);
		return -1;
	}
	if (mux_sel == SPIM_EXT_MUX_BMC_PCH) {
		spif_switch_to_filter(dev);
		spif_operation_mode_config(dev, true);
		spif_passthrough_analog_mux_enable(dev, true);
	} else {
		// int ret;
		spif_switch_to_master_force(dev);
		if (!spif_pinctrl_master_mode_check(dev)) {
			LOG_ERR("%s is not in master pinctrl state", dev_name);
			return -1;
		}
		// ret = select_master_cs_by_monitor(dev_name);
		// if (ret) {
		// 	LOG_ERR("Failed to switch CS for %s, ret=%d", dev_name, ret);
		// 	return ret;
		// }
	}
	return 0;
}
