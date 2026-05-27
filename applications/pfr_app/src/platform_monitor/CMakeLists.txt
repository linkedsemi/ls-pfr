
# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT
if (CONFIG_DT_HAS_LINKEDSEMI_PFR_GPIO_BHS_ENABLED)
	target_sources(app PRIVATE platform/platform_monitor_bhs.c)
elseif (CONFIG_DT_HAS_LINKEDSEMI_PFR_GPIO_EGS_ENABLED)
	target_sources(app PRIVATE platform/platform_monitor_egs.c)
elseif (CONFIG_DT_HAS_LINKEDSEMI_PFR_GPIO_GENOA_ENABLED)
	target_sources(app PRIVATE platform/platform_monitor_genoa.c)
elseif (CONFIG_DT_HAS_LINKEDSEMI_PFR_GPIO_OKS_ENABLED)
	target_sources(app PRIVATE platform/platform_monitor_oks.c)
else ()
	# default to bhs
	target_sources(app PRIVATE platform/platform_monitor_bhs.c)
endif()

target_sources(app PRIVATE platform_monitor.c spim_monitor.c)
