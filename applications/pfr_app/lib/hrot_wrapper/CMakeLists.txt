# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT


zephyr_interface_library_named(hrot_wrapper)

target_include_directories(hrot_wrapper INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

zephyr_library()

set(WRAPPER_DIR ${CMAKE_CURRENT_LIST_DIR})

# Collect the Source Build Files
file(GLOB_RECURSE WRAPPER_SOURCES "${WRAPPER_DIR}/*.c")

set(WRAPPER_INCLUDES ${WRAPPER_DIR})
# cerberus 在应用目录 pfr_app/middlewares/cerberus，用应用根目录定位
set(CERBERUS_ROOT ${CMAKE_SOURCE_DIR}/middlewares/cerberus)

zephyr_library_sources(
	${WRAPPER_SOURCES}
)

zephyr_library_include_directories(
	${CERBERUS_ROOT}/core/
	${CERBERUS_ROOT}/projects/
	${CERBERUS_ROOT}/projects/zephyr
	${WRAPPER_INCLUDES}/
	../hrot_hal
)

zephyr_library_link_libraries(hrot_wrapper)

# 让 app 链接 hrot_wrapper 时能拉入本目录的 .c 实现（否则会 undefined reference）
target_link_libraries(hrot_wrapper INTERFACE ${ZEPHYR_CURRENT_LIBRARY})
