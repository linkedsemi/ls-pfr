# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT


set(HROT_PORT_ROOT ${CMAKE_CURRENT_LIST_DIR} CACHE INTERNAL "HROT_PORT_ROOT")

zephyr_interface_library_named(hrot_hal)

target_include_directories(hrot_hal INTERFACE
	${CMAKE_CURRENT_SOURCE_DIR}
	${CERBERUS_ROOT}/core
	${CERBERUS_ROOT}/projects/zephyr
)

zephyr_library()

set(HROT_MIDDLEWARE_ROOT ${CMAKE_CURRENT_LIST_DIR} CACHE INTERNAL "HROT_MIDDLEWARE_ROOT")
set(CERBERUS_ROOT ${CMAKE_SOURCE_DIR}/middlewares/cerberus)

zephyr_library_sources(
	${HROT_MIDDLEWARE_ROOT}/crypto/hash_linkedsemi.c
	${HROT_MIDDLEWARE_ROOT}/crypto/ecdsa_linkedsemi.c
	${HROT_MIDDLEWARE_ROOT}/flash/flash_linkedsemi.c
	${HROT_MIDDLEWARE_ROOT}/gpio/gpio_linkedsemi.c
	${HROT_MIDDLEWARE_ROOT}/gpio/platform/gpio_bhs.c
)

zephyr_library_sources_ifdef(CONFIG_CERBERUS_PFR ${HROT_MIDDLEWARE_ROOT}/crypto/rsa_linkedsemi.c)

zephyr_library_include_directories(
	.
	${CERBERUS_ROOT}/core
	${CERBERUS_ROOT}/projects/zephyr
	$ENV{ZEPHYR_BASE}/build/zephyr/include/generated/
	$ENV{ZEPHYR_BASE}/include/storage/
	${PFR_TPM_MODULE_DIR}/include
	${PFR_TPM_MODULE_DIR}/drivers/pfr/spi
)

zephyr_library_link_libraries(hrot_hal)

target_link_libraries(hrot_hal INTERFACE ${ZEPHYR_CURRENT_LIBRARY})
