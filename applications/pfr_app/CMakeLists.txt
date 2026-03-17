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
zephyr_link_libraries(middlewares)
# 不通过 zephyr_link_libraries(mbedTLSBase) 添加，避免 offsets -> mbedTLSBase -> zephyr_generated_headers -> offsets 循环依赖

# middlewares/flash_util.c 使用 k_msgq_*，但 libmiddlewares.a 在链接顺序上位于 libkernel.a 之后。
# 在 --no-whole-archive 模式下，链接器处理 libkernel.a 时若尚无对 z_impl_k_msgq_* 的引用，
# 则不会提取 msg_q.o；等到处理 libmiddlewares.a 时已无法回头。
# -u 选项提前声明这些符号"已被需要"，强制链接器在处理 libkernel.a 时就提取 msg_q.o。
# Zephyr 自身也用同样方式处理 _OffsetAbsSyms / _ConfigAbsSyms。
zephyr_ld_options(-Wl,-u,z_impl_k_msgq_get)
zephyr_ld_options(-Wl,-u,z_impl_k_msgq_put)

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
add_subdirectory(lib)
add_subdirectory(middlewares)

# pfr_util.c 中 verify_signature 使用 mbedtls ECDSA/MPI，仅链到 app 目标，不加入 zephyr_interface，避免与 offsets 循环依赖
if(TARGET mbedTLSBase)
  target_link_libraries(app PRIVATE mbedTLSBase)
endif()
