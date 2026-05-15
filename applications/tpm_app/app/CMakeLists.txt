cmake_minimum_required(VERSION 3.20.0)

# Required so that Zephyr finds our custom boards. This does not disable lookup
# of boards from Zephyr repo.
set(BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(app LANGUAGES C VERSION 0.1.0)
zephyr_compile_options(-I${CMAKE_CURRENT_SOURCE_DIR}/../wolf)

# Optional: tpm_app_test.c + debug.c (hardware smoke, bypass table, tpmdbg). Default off to shrink image.
option(TPM_APP_BUILD_TEST "Build src/test/tpm_app_test.c and src/test/debug.c" OFF)

target_sources(app PRIVATE
    src/main.c
    src/tpm/plat/cancel.c
    src/tpm/plat/clock.c
    src/tpm/plat/entropy.c
    src/tpm/plat/locality.c
    src/tpm/plat/nv.c
    src/tpm/plat/physical_presence.c
    src/tpm/plat/power.c
    src/tpm/plat/run_command.c
    src/tpm/plat/unique.c
    src/tpm/init.c
)
target_include_directories(app PRIVATE include)
target_link_libraries(app PRIVATE ms-tpm-20-ref)
#Compile the wolf file in this folder first!!!!solve SET conflict
if(TARGET ms-tpm-20-ref)
  target_include_directories(ms-tpm-20-ref BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../wolf
  )
endif()

target_compile_definitions(app PRIVATE WOLFSSL_USER_SETTINGS)

if(TPM_APP_BUILD_TEST)
  target_sources(app PRIVATE src/test/tpm_app_test.c src/test/debug.c)
  target_include_directories(app PRIVATE src/test)
  target_compile_definitions(app PRIVATE TPM_APP_BUILD_TEST=1)
else()
  target_compile_definitions(app PRIVATE TPM_APP_BUILD_TEST=0 ENABLE_TWPM_BYPASS_TEST=0)
endif()
