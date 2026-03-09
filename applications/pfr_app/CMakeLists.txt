# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hello_pfr)

zephyr_link_libraries(hrot_hal)
zephyr_link_libraries(hrot_wrapper)

target_include_directories(app PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${CMAKE_CURRENT_SOURCE_DIR}/middlewares/cerberus/core
)
add_subdirectory(src)
add_subdirectory(lib)
add_subdirectory(middlewares)
