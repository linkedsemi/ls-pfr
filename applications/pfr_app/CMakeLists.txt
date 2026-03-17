# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

# 必须在 find_package(Zephyr) 之前设置；工作区根为 new_tpmpfr_poject 时模块在 modules/zephyr_pfr_tpm
get_filename_component(PFR_TPM_MODULE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../modules/lib/zephyr_pfr_tpm ABSOLUTE)
set(EXTRA_ZEPHYR_MODULES ${PFR_TPM_MODULE_DIR})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hello_pfr)

# zephyr_link_libraries(hrot_hal)
# zephyr_link_libraries(hrot_wrapper)
# hrot_wrapper 的 flash_wrapper_init 等会调用 platform_mutex_init，其实现于 middlewares 的 platform.c
# zephyr_link_libraries(middlewares)

# 显式添加 i2c_filter 头文件路径，确保 #include <i2c_filter.h> 可找到
target_include_directories(app PRIVATE
    # ${PFR_TPM_MODULE_DIR}/include
    # ${PFR_TPM_MODULE_DIR}/drivers/pfr/i2c
    # ${PFR_TPM_MODULE_DIR}/drivers/pfr/spi
)


target_include_directories(app PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src
	# ${CMAKE_CURRENT_SOURCE_DIR}/middlewares/cerberus/core
	# ${CMAKE_CURRENT_SOURCE_DIR}/middlewares/cerberus/projects/zephyr
)
add_subdirectory(src)
# add_subdirectory(lib)
# add_subdirectory(middlewares)
