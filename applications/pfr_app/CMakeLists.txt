# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

# 必须在 find_package(Zephyr) 之前设置；工作区根为 new_tpmpfr_poject 时模块在 modules/zephyr_pfr_tpm
get_filename_component(PFR_TPM_MODULE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../modules/lib/zephyr_pfr_tpm ABSOLUTE)
set(EXTRA_ZEPHYR_MODULES ${PFR_TPM_MODULE_DIR})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hello_pfr)

zephyr_link_libraries(hrot_hal)
zephyr_link_libraries(hrot_wrapper)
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
    ${PFR_TPM_MODULE_DIR}/include
    ${PFR_TPM_MODULE_DIR}/drivers/pfr/i2c
    ${PFR_TPM_MODULE_DIR}/drivers/pfr/spi
)


target_include_directories(app PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${CMAKE_CURRENT_SOURCE_DIR}/middlewares/cerberus/core
	${CMAKE_CURRENT_SOURCE_DIR}/middlewares/cerberus/projects/zephyr
)
add_subdirectory(src)
add_subdirectory(lib)
add_subdirectory(middlewares)

# pfr_util.c 中 verify_signature 使用 mbedtls ECDSA/MPI，仅链到 app 目标，不加入 zephyr_interface，避免与 offsets 循环依赖
if(TARGET mbedTLSBase)
  target_link_libraries(app PRIVATE mbedTLSBase)
endif()

# 在 zephyr.bin 生成之后：加 PFR 安全头 -> pfr_app.bin，再双份拷贝 -> pfr_app_double.bin
# 不能用 add_custom_command(TARGET zephyr_final POST_BUILD)：zephyr_final 在 zephyr/
# 子目录创建，与应用顶层 CMakeLists 不在同一 directory scope，会报错。
if(CONFIG_BUILD_OUTPUT_BIN)
  set(pfr_build_tools ${CMAKE_CURRENT_SOURCE_DIR}/build_tools)
  set(pfr_header_tool ${pfr_build_tools}/pfr_app_header_add_secure.py)
  set(pfr_header_show_tool ${pfr_build_tools}/pfr_app_header_show.py)
  set(pfr_bin_merge_tool ${pfr_build_tools}/bin_merge.py)
  set(pfr_p384_key ${pfr_build_tools}/rk384_prv.pem)
  set(boot_ram_header_double_bin ${CMAKE_CURRENT_SOURCE_DIR}/boot/bin/boot_ram_header_double.bin)
  set(pfr_zephyr_bin_dir ${APPLICATION_BINARY_DIR}/zephyr)
  set(pfr_zephyr_bin ${pfr_zephyr_bin_dir}/${CONFIG_KERNEL_BIN_NAME}.bin)
  set(pfr_app_bin ${pfr_zephyr_bin_dir}/pfr_app.bin)
  set(pfr_app_double_bin ${pfr_zephyr_bin_dir}/pfr_app_double.bin)
  set(pfr_app_and_boot_double_bin ${pfr_zephyr_bin_dir}/pfr_app_and_boot_double.bin)

  add_custom_command(
    OUTPUT ${pfr_app_bin} ${pfr_app_double_bin} ${pfr_app_and_boot_double_bin}
    COMMAND ${PYTHON_EXECUTABLE} ${pfr_header_tool}
            ${pfr_zephyr_bin} ${pfr_app_bin}
            --p384-private-key ${pfr_p384_key}
    COMMAND ${PYTHON_EXECUTABLE} ${pfr_header_show_tool} ${pfr_app_bin}
    COMMAND ${PYTHON_EXECUTABLE} ${pfr_bin_merge_tool}
            -i ${pfr_app_bin}
            -a 0x0
            -i2 ${pfr_app_bin}
            -a2 0x60000
            -o ${pfr_app_double_bin}
    COMMAND ${PYTHON_EXECUTABLE} ${pfr_bin_merge_tool}
            -i ${boot_ram_header_double_bin}
            -a 0x0
            -i2 ${pfr_app_double_bin}
            -a2 0x20000
            -o ${pfr_app_and_boot_double_bin}
    DEPENDS ${pfr_zephyr_bin} ${boot_ram_header_double_bin}
    WORKING_DIRECTORY ${pfr_zephyr_bin_dir}
    COMMENT "Generate pfr_app.bin and pfr_app_double.bin from ${CONFIG_KERNEL_BIN_NAME}.bin"
    VERBATIM
  )
  add_custom_target(
    pfr_app_packaged_images ALL
    DEPENDS ${pfr_app_bin} ${pfr_app_double_bin} ${pfr_app_and_boot_double_bin}
  )
endif()
