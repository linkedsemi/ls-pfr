# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT

# Generate linkedsemi-zephyr-project version header

target_sources(app PRIVATE main.c)

# Common layer
add_subdirectory(LinkedsemiStateMachine)
add_subdirectory(common)
add_subdirectory(engineManager)
add_subdirectory(i2c)
add_subdirectory(i3c)
add_subdirectory(include)

add_subdirectory(manifestProcessor)
add_subdirectory(pfr)
add_subdirectory(platform_monitor)
add_subdirectory(Smbus_mailbox)
add_subdirectory(burn_flash)
add_subdirectory_ifdef(CONFIG_PFR_MCTP mctp)
add_subdirectory(spi_filter)
add_subdirectory(watchdog_timer)

# Vendor specific layer
add_subdirectory_ifdef(CONFIG_INTEL_PFR intel_pfr)
add_subdirectory_ifdef(CONFIG_CERBERUS_PFR cerberus_pfr)
add_subdirectory_ifdef(CONFIG_SHELL testShell)
