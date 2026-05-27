# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT

set(CERBERUS_ROOT ${CMAKE_SOURCE_DIR}/middlewares/cerberus)
set(CERBERUS_ZEPHYR_DIR ${CMAKE_CURRENT_LIST_DIR})
set(CERBERUS_CORE_DIR ${CERBERUS_ROOT}/core)
set(CERBERUS_PLATFORM_DIR ${CERBERUS_ROOT}/projects/zephyr)

zephyr_interface_library_named(cerberus)
# 使用 CERBERUS_ROOT 保证 core 与 projects/zephyr 路径正确，供 ecc.h 等找到 platform_config.h
target_include_directories(cerberus INTERFACE
	${CERBERUS_ROOT}/core
	${CERBERUS_ROOT}/projects/zephyr
)
# 显式命名为 middlewares，便于 app 通过 zephyr_link_libraries(middlewares) 链接
zephyr_library_named(middlewares)
# 不链接 mbedTLS：Zephyr 中 mbedTLS 为 INTERFACE 库，会变成 -lmbedTLS 导致 ld 报错。
# 若后续加入需 mbedtls 的 cerberus 源（如 hash_mbedtls.c），请在 app 中 zephyr_link_libraries(mbedTLSBase mbedTLSCrypto mbedTLSX509) 等实现库。
zephyr_library_link_libraries(hrot_hal)
zephyr_library_include_directories(
	${CERBERUS_ROOT}/core
	${CERBERUS_ROOT}/projects/zephyr
	${CMAKE_SOURCE_DIR}/src
)

file(GLOB_RECURSE CERBERUS_CORE_SOURCES "${CERBERUS_ROOT}/core/*.c")
file(GLOB_RECURSE CERBERUS_PLATFORM_SOURCES "${CERBERUS_PLATFORM_DIR}/*.c")

zephyr_library_sources(
	${CERBERUS_PLATFORM_SOURCES}

	# cmd_interface
	# ${CERBERUS_CORE_DIR}/cmd_interface/cmd_interface_system.c
	# common
	${CERBERUS_CORE_DIR}/common/buffer_util.c
	# crypto
	${CERBERUS_CORE_DIR}/crypto/hash.c
	# flash
	${CERBERUS_CORE_DIR}/flash/flash_common.c
	${CERBERUS_CORE_DIR}/flash/flash_util.c
	${CERBERUS_CORE_DIR}/flash/spi_flash.c

	# logging
	# ${CERBERUS_CORE_DIR}/logging/debug_log.c
	# ${CERBERUS_CORE_DIR}/logging/logging_memory.c
	# manifest
	${CERBERUS_CORE_DIR}/manifest/manifest_flash.c
	${CERBERUS_CORE_DIR}/manifest/pfm/pfm_flash.c

)

if (CONFIG_CERBERUS_MCTP)
	zephyr_library_sources(
		${CERBERUS_CORE_DIR}/cmd_interface/cmd_channel.c
		${CERBERUS_CORE_DIR}/cmd_interface/device_manager.c
		${CERBERUS_CORE_DIR}/common/observable.c
		${CERBERUS_CORE_DIR}/crypto/checksum.c
		${CERBERUS_CORE_DIR}/mctp/cmd_interface_mctp_control.c
		${CERBERUS_CORE_DIR}/mctp/mctp_base_protocol.c
		${CERBERUS_CORE_DIR}/mctp/mctp_control_protocol_commands.c
		${CERBERUS_CORE_DIR}/mctp/mctp_interface.c
		${CERBERUS_CORE_DIR}/mctp/port/mctp_port.c
		${CERBERUS_CORE_DIR}/mctp/port/mctp_port_stubs.c
	)
endif ()

zephyr_compile_definitions(
	CMD_ENABLE_ISSUE_REQUEST
	ENABLE_DEBUG_COMMANDS
	ECC_ENABLE_GENERATE_KEY_PAIR
	ECC_ENABLE_ECDH
	HASH_ENABLE_SHA256
	HASH_ENABLE_SHA384
	HASH_ENABLE_SHA1
	X509_ENABLE_CREATE_CERTIFICATES
	X509_ENABLE_AUTHENTICATION
	RSA_ENABLE_PRIVATE_KEY
	RSA_ENABLE_DER_PUBLIC_KEY
	LOGGING_SUPPORT_DEBUG_LOG
)
