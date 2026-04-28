#include "platform.h"
#include "otp_config.h"
#include "boot_port.h"
#include "boot.h"
#include "log.h"
#include <ctype.h>
#include "reg_sysc_sec_cpu.h"
#include "reg_sysc_sec_awo.h"
#include "reg_sec_pmu_rg.h"
#include "ls_hal_otp_ctrl.h"
#include "ls_hal_otbn_hash.h"
#include "ls_hal_otbn_sm2.h"
#include "ls_hal_otbn_ecc256.h"
#include "ls_hal_otbn_ecc384.h"
#include "ls_hal_otbn_sha.h"
#include "ls_otbn_ecc.h"
#include "ls_hal_sm4.h"
#include "ls_hal_crc.h"
#include "ls_hal_flash.h"
#include "ls_hal_crc.h"
#include "ls_hal_crypt.h"
#include "ls_hal_qspiv2.h"
#include "ls_hal_cache.h"
#include "ls_hal_iwdg.h"
#include "ls_msp_uart.h"
#include "ls_hal_uart.h"
#include "sdk_default_config.h"
#include "cpu.h"
#include "ls_dbg.h"
#include "hal_flash_int.h"
#include "field_manipulate.h"
// #include "zephyr/logging/log_ctrl.h"
// #include "ls_msp_qspiv2.h"
int crypt_mbedtls_ecdsa_verify_middlelayer(uint8_t *public_key_x, uint8_t *public_key_y,
                                           const uint8_t *digest, size_t length,
                                           uint8_t *signature_r, uint8_t *signature_s);
int crypt_mbedtls_sm2_verify_middlelayer(uint8_t *public_key,
                                         const uint8_t *digest, size_t length,
                                         uint8_t *signature_r, uint8_t *signature_s);
extern uint32_t __next_ram_size;
struct boot_otp otp_cfg;
uint8_t temp_buf[TEMP_BUF_SIZE];

#define FLASH_BASE_ADDRESS 0x8000000
#define IMAGE_A_OFFSET     0x20000
#define IMAGE_B_OFFSET     0x80000

bool boot_io_read(uint8_t pin)
{
    return (SEC_PMU->MODE_PAD_OE_DIN >> pin) & 0x1;
}


void boot_flash_read(uint32_t offset, uint8_t *data, uint32_t length)
{
    hal_flash_multi_io_read(offset, data, length);
}

void boot_otp_read(uint32_t offset, uint8_t *data, uint32_t length)
{
    HAL_OTP_Read(offset, data, length);
}

uint32_t boot_crc32(uint8_t *data, uint32_t length)
{
    return HAL_LSCRC_CRC_CALC(&CRC32_PARAM, data, length);
}

void boot_flash_start_xip(void)
{
    pinmux_hal_flash_quad_init();
    hal_flashx_continuous_mode_start(&flash1);
    lsqspiv2_direct_quad_read_config(LSQSPIV2, false);

    lscache_cache_enable(1);
}

static bool boot_nonsecure(uint32_t *exe_addr, uint32_t offset)
{
    imageHeader_t header;
    boot_flash_read(offset, (uint8_t *)&header, sizeof(imageHeader_t));

    uint32_t crc = boot_crc32((uint8_t *)&header, sizeof(imageHeader_t) - sizeof(uint32_t));
    if (crc != header.header_crc)
        return false;

    if (SRAM1_ADDR > header.exe_addr) {
        // *exe_addr = header.exe_addr;
        *exe_addr = FLASH_BASE_ADDRESS + offset + sizeof(imageHeader_t); //0x100 : header size
        // boot_flash_start_xip(offset);
    } else {
        if ((uint32_t)&__next_ram_size < header.length) {
            return false;
        }
        *exe_addr = header.exe_addr;
        boot_flash_read(offset + header.offset, (uint8_t *)header.exe_addr, header.length);
    }
    return true;
}

void goto_next(void *exe_addr)
{
    LOG_I("GoTo Next Addr aaa: 0x%x", exe_addr);
    void (*goto_sbl)();
    goto_sbl = (void *)exe_addr;
    __set_MTVT((uint32_t)0);
    goto_sbl();
}

static void set_runtime_cfg()
{
    log_en = otp_cfg.startup_param.log_uart_en;
    if (log_en) {
        log_output_fn = log_output;
        log_hex_output_fn = log_hex_output;
    }

    // qspiv2_global_int_disable_fn = enter_critical;
    // qspiv2_global_int_restore_fn = exit_critical;

    flash1.reg = (void *)LSQSPIV2;
    flash1.dual_mode_only = false;
    flash1.continuous_mode_enable = false;
    flash1.writing = false;
    flash1.suspend_count = 0;
    flash1.continuous_mode_on = false;
    flash1.addr4b = false;

//    pinmux_hal_flash_quad_init();
}

static void boot_flash_swint_init()
{
    MODIFY_REG(CLIC->CLICCFG,CLIC_CLICCFG_NLBIT_Msk,0xf<<CLIC_CLICCFG_NLBIT_Pos);
    rv_set_int_isr(FLASH_SWINT_NUM,FLASH_SWINT_HANDLER);
    CLIC->CLICINT[FLASH_SWINT_NUM].ATTR = 1 << CLIC_INTATTR_TRIG_Pos;
    csi_vic_set_prio(FLASH_SWINT_NUM,0xf);
    csi_vic_clear_pending_irq(FLASH_SWINT_NUM);
    csi_vic_enable_irq(FLASH_SWINT_NUM);
}

static void cpu_600M_ahb_300M_qspi_200M_init()
{
    SYSC_SEC_AWO->PD_AWO_CLK_CTRL1 = FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_PBUS0, 0x0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_PBUS1, 0x0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_PBUS2, 0x0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_PBUS3, 0x0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_PBUS4, 0x3)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_DIV_HBUS, 0x1)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_OTP, 0x1);
    SYSC_SEC_AWO->CLKG_DIV_DPLL = SYSC_SEC_AWO_CLKG_DIV_DPLL_CLR_MASK;
    SYSC_SEC_AWO->PD_AWO_CLK_CTRL0 =
                                  // FIELD_BUILD(SYSC_SEC_AWO_CLK_DIV_PARA_HBUS_M1, 0x1)
                                     FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS, 0x1)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS_M1, 0x1) /* set ahb_clk = 1/2 * cpu_clk */
                                 //| FIELD_BUILD(SYSC_SEC_AWO_HSE_DCT_EN, 0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_HBUS_FLT_CTRL, 0x9)
                                   | FIELD_BUILD(SYSC_SEC_AWO_QSPI_FLT_CTRL, 0x9)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_QSPI, 0x1)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS_FLT, 0x2)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_QSPI_FLT, 0x2);
    SYSC_SEC_AWO->CLKG_DIV_DPLL = SYSC_SEC_AWO_CLKG_DIV_DPLL_SET_MASK;
    SYSC_SEC_AWO->PD_AWO_CLK_CTRL0 =
                                  // FIELD_BUILD(SYSC_SEC_AWO_CLK_DIV_PARA_HBUS_M1, 0x1)
                                     FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS, 0x10)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS_M1, 0x1)
                                 //| FIELD_BUILD(SYSC_SEC_AWO_HSE_DCT_EN, 0)
                                   | FIELD_BUILD(SYSC_SEC_AWO_HBUS_FLT_CTRL, 0x9)
                                   | FIELD_BUILD(SYSC_SEC_AWO_QSPI_FLT_CTRL, 0x9)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_QSPI, 0x10)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_HBUS_FLT, 0x2)
                                   | FIELD_BUILD(SYSC_SEC_AWO_CLK_SEL_QSPI_FLT, 0x2);
}

static void enable_dpll()
{
    CLEAR_BIT(SYSC_SEC_AWO->DPLL1_CTRL1, SYSC_SEC_AWO_DPLL1_CTRL1_PLL1_CLKREF_SEL_MASK); /* clkin */
    SET_BIT(SYSC_SEC_AWO->DPLL1_CTRL1, SYSC_SEC_AWO_DPLL1_CTRL1_PLL1_EN_MASK); /* clr reset */
    SET_BIT(SYSC_SEC_AWO->DPLL1_CTRL1, SYSC_SEC_AWO_DPLL1_CTRL1_PLL1_RSTN_MASK); /* enable pll1 */
    while(0 == READ_BIT(SYSC_SEC_AWO->DPLL_LOCK, SYSC_SEC_AWO_DPLL1_LOCK_MASK));

    CLEAR_BIT(SYSC_SEC_AWO->DPLL2_CTRL1, SYSC_SEC_AWO_DPLL2_CTRL1_PLL2_CLKREF_SEL_MASK); /* clkin */
    SET_BIT(SYSC_SEC_AWO->DPLL2_CTRL1, SYSC_SEC_AWO_DPLL2_CTRL1_PLL2_EN_MASK); /* clr reset */
    SET_BIT(SYSC_SEC_AWO->DPLL2_CTRL1, SYSC_SEC_AWO_DPLL2_CTRL1_PLL2_RSTN_MASK); /* enable pll2 */
    while(0 == READ_BIT(SYSC_SEC_AWO->DPLL_LOCK, SYSC_SEC_AWO_DPLL2_LOCK_MASK));
}


void platform_init()
{
    __enable_irq();

    boot_otp_read(0x0, (uint8_t *)&otp_cfg, sizeof(otp_cfg));
    set_runtime_cfg();

    LSCACHE->CCR = FIELD_BUILD(LSCACHE_EN, 0);
    if ((0 == READ_BIT(SYSC_SEC_AWO->DPLL_LOCK, SYSC_SEC_AWO_DPLL1_LOCK_MASK))
        && (0 == READ_BIT(SYSC_SEC_AWO->DPLL_LOCK, SYSC_SEC_AWO_DPLL2_LOCK_MASK))) {
        enable_dpll();
        cpu_600M_ahb_300M_qspi_200M_init();
    }

    hal_flashx_init(&flash1);

    boot_flash_swint_init();
    uint8_t jedec_id[3] = {};
    hal_flashx_read_id(&flash1, jedec_id);
    if ((jedec_id[0] != 0) && (jedec_id[1] != 0) && (jedec_id[2] != 0)) {
        if ((2 << (jedec_id[2] - 1)) > (16 << 20)) {
            flash1.addr4b = true;
        }
    } else {
        while(1);
    }
    // hal_flash_qe_status_read_and_set();

    if (log_en) {
        LOG_INIT();
    }
    HAL_SM4_Init();
    HAL_OTBN_Init();
    HAL_LSCRC_Init();
    HAL_LSCRYPT_Init();
    HAL_LSCRYPT_Block_Padding_Mode_Set(Padding_None);


}

static uint32_t get_image_offset(uint8_t flow)
{
    uint32_t offset;
    switch (flow)
    {
    case BOOT_START_FROM_A:
        offset = IMAGE_A_OFFSET;
        break;
    case BOOT_START_FROM_B:
        offset = IMAGE_B_OFFSET;
        break;
    default:
        while (1) ;
        break;
    }
    return offset;
}

void boot_sha256_flash(uint32_t offset, uint32_t length, uint8_t hash_val[HASH_SHA256_LENGTH])
{
    HAL_OTBN_HASH_Init(OTBN_HASH_ALGO_SHA256);
    for (uint32_t i = 0; i < length / TEMP_BUF_SIZE; i++)
    {
        boot_flash_read(offset, temp_buf, TEMP_BUF_SIZE);
        HAL_OTBN_HASH_Update(OTBN_HASH_ALGO_SHA256, temp_buf, TEMP_BUF_SIZE);
        offset += TEMP_BUF_SIZE;
    }
    if (length % TEMP_BUF_SIZE)
    {
        boot_flash_read(offset, temp_buf, length % TEMP_BUF_SIZE);
        HAL_OTBN_HASH_Update(OTBN_HASH_ALGO_SHA256, temp_buf, length % TEMP_BUF_SIZE);
    }
    HAL_OTBN_HASH_Final(OTBN_HASH_ALGO_SHA256, hash_val);
}
void boot_sha384_flash(uint32_t offset, uint32_t length, uint8_t hash_val[HASH_SHA384_LENGTH])
{
    HAL_OTBN_HASH_Init(OTBN_HASH_ALGO_SHA384);
    for (uint32_t i = 0; i < length / TEMP_BUF_SIZE; i++)
    {
        boot_flash_read(offset, temp_buf, TEMP_BUF_SIZE);
        HAL_OTBN_HASH_Update(OTBN_HASH_ALGO_SHA384, temp_buf, TEMP_BUF_SIZE);
        offset += TEMP_BUF_SIZE;
    }
    if (length % TEMP_BUF_SIZE)
    {
        boot_flash_read(offset, temp_buf, length % TEMP_BUF_SIZE);
        HAL_OTBN_HASH_Update(OTBN_HASH_ALGO_SHA384, temp_buf, length % TEMP_BUF_SIZE);
    }
    HAL_OTBN_HASH_Final(OTBN_HASH_ALGO_SHA384, hash_val);
}
void boot_sm3_flash(uint32_t offset, uint32_t length, uint8_t hash_val[HASH_SM3_LENGTH])
{
    HAL_OTBN_SM3_Init();
    for (uint32_t i = 0; i < length / TEMP_BUF_SIZE; i++)
    {
        boot_flash_read(offset, temp_buf, TEMP_BUF_SIZE);
        HAL_OTBN_SM3_Update(temp_buf, TEMP_BUF_SIZE);
        offset += TEMP_BUF_SIZE;
    }
    if (length % TEMP_BUF_SIZE)
    {
        boot_flash_read(offset, temp_buf, length % TEMP_BUF_SIZE);
        HAL_OTBN_SM3_Update(temp_buf, length % TEMP_BUF_SIZE);
    }
    HAL_OTBN_SM3_Final(hash_val);
}

static void hash_calc(uint8_t hash_algo_id, uint32_t start_addr, uint32_t length, uint8_t *hash_val)
{
    switch (hash_algo_id) {
        case BOOT_HASH_ALGO_ID_TYPE_SHA256:
            boot_sha256_flash(start_addr, length, hash_val);
            break;
        case BOOT_HASH_ALGO_ID_TYPE_SHA384:
            boot_sha384_flash(start_addr, length, hash_val);
            break;
        case BOOT_HASH_ALGO_ID_TYPE_SM3:
            boot_sm3_flash(start_addr, length, hash_val);
            break;
        default:
            LOG_RAW("...not supported hash_algo_id...\r\n");
            break;
    }
}

/* ECC Function */
bool boot_ecc_verify(enum BOOT_ECC_CURVE_TYPE curve, uint8_t *pubkey_x, uint8_t *pubkey_y, uint8_t *msg, uint8_t *sign)
{
    uint32_t length = curve == BOOT_ECC_Curve_P384 ? 0x30 : 0x20;

    switch (curve)
    {
    case BOOT_ECC_Curve_P384:
        return crypt_mbedtls_ecdsa_verify_middlelayer(pubkey_x, pubkey_y, msg, length, sign, sign + length) == 0;
    case BOOT_ECC_Curve_SM2:
        return crypt_mbedtls_sm2_verify_middlelayer(pubkey_x, msg, length, sign, sign + length) == 0;
    default:
        return false;
    }
}


static bool sign_verify(imageHeader_t *image_header, uint32_t offset)
{
    uint8_t publicKey[0x60];
    keyHeader_t *publicKey_header = &otp_cfg.key_header[image_header->public_key_id];

    boot_otp_read(OTP_OFFSET_KEY_START + publicKey_header->offset * 0x10, publicKey, 0x60);

    /* 计算hash值，并进行ECC验证 */
    uint8_t hash_val[HASH_MAX_LENGTH];
    hash_calc(image_header->hash_algo_id, offset + 0x100, image_header->length, hash_val);
    LOG_RAW("hash algo id %d, offset = %d, length = %d\r\n", image_header->hash_algo_id, offset, image_header->length);
    LOG_HEX(hash_val, HASH_MAX_LENGTH);
    LOG_RAW("sign:");
    LOG_HEX(image_header->sign, 0x60);
    LOG_HEX(publicKey, 0x60);
    LOG_RAW("\r\n");
    uint8_t curve = BOOT_ECC_Curve_NONE;
    uint8_t length = 0x20;
    if (publicKey_header->type == OTP_KEYHeader_Type_P256)
        curve = BOOT_ECC_Curve_P256;
    else if (publicKey_header->type == OTP_KEYHeader_Type_ECC_ECSDA_PubKey) {
        curve = BOOT_ECC_Curve_P384;
        length = 0x30;
    } else if (publicKey_header->type == OTP_KEYHeader_Type_ECC_SM2_PubKey)
        curve = BOOT_ECC_Curve_SM2;
    return boot_ecc_verify(curve, publicKey, &publicKey[length], hash_val, image_header->sign);
}

static bool boot_verify_flow(uint32_t offset)
{
    imageHeader_t header;
    boot_flash_read(offset, (uint8_t *)&header, sizeof(imageHeader_t));

    if (header.test_word[0] != TEST_WORD0 || header.test_word[1] != TEST_WORD1)
        return false;
    LOG_I("\t test_word pass");

    uint32_t crc = boot_crc32((uint8_t *)&header, sizeof(imageHeader_t) - sizeof(uint32_t));
    if (crc != header.header_crc)
        return false;
    LOG_I("\t header_crc pass");


    if (sign_verify(&header, offset) == false)
        return false;
    LOG_I("\t sign_verify pass");
    return true;
}

static uint32_t align_up_u32(uint32_t value, uint32_t align)
{
    return (value + align - 1U) & ~(align - 1U);
}

static void boot_flash_erase_range(uint32_t start, uint32_t size)
{
    if (size == 0U) {
        return;
    }

    uint32_t erase_start = start & ~(FLASH_SECTOR_SIZE - 1U);
    uint32_t erase_end = align_up_u32(start + size, FLASH_SECTOR_SIZE);

    for (uint32_t offset = erase_start; offset < erase_end; offset += FLASH_SECTOR_SIZE) {
        hal_flash_sector_erase(offset);
    }
}

static void boot_flow_recovery(uint32_t src_offset, uint32_t dst_offset)
{
    /* Recover one partition from the other (header + image payload). */
    imageHeader_t header;
    boot_flash_read(src_offset, (uint8_t *)&header, sizeof(imageHeader_t));
    LOG_RAW("header length: %d, header offset: %d\r\n", header.length, header.offset);

    /* Erase destination header + destination payload area before programming. */
    boot_flash_erase_range(dst_offset, sizeof(imageHeader_t));
    boot_flash_erase_range(dst_offset + header.offset, align_up_u32(header.length, 1024U));

    hal_flashx_multi_io_page_program(&flash1, dst_offset, (uint8_t *)&header, sizeof(imageHeader_t));
    uint8_t image[256];
    for (int i = 0; i < header.length / 256; i++) {
        boot_flash_read(src_offset + header.offset + i * 256, image, 256);
        hal_flashx_multi_io_page_program(&flash1, dst_offset + header.offset + i * 256, image, 256);
    }
    if (header.length % 256) {
        boot_flash_read(src_offset + header.offset + header.length - header.length % 256, image, header.length % 256);
        hal_flashx_multi_io_page_program(&flash1, dst_offset + header.offset + header.length - header.length % 256, image, header.length % 256);
    }
}

static void boot_flow(bool secure_mode)
{
    uint32_t exe_addr;
    uint32_t offset = IMAGE_A_OFFSET;

    LOG_RAW("offset = %x\r\n", offset);
    if (secure_mode) {
        bool image_a_valid = boot_verify_flow(IMAGE_A_OFFSET);
        bool image_b_valid = boot_verify_flow(IMAGE_B_OFFSET);
        LOG_I("image_a_valid = %d, image_b_valid = %d", image_a_valid, image_b_valid);
        if (image_a_valid && !image_b_valid) {
            boot_flow_recovery(IMAGE_A_OFFSET, IMAGE_B_OFFSET);
            image_b_valid = boot_verify_flow(IMAGE_B_OFFSET);
        } else if (!image_a_valid && image_b_valid) {
            boot_flow_recovery(IMAGE_B_OFFSET, IMAGE_A_OFFSET);
            image_a_valid = boot_verify_flow(IMAGE_A_OFFSET);
        }

        if (image_a_valid) {
            offset = IMAGE_A_OFFSET;
        } else if (image_b_valid) {
            offset = IMAGE_B_OFFSET;
        } else {
            while (1) {
                HAL_IWDG_Refresh();
            }
        }
    }

    if (boot_nonsecure(&exe_addr, offset) == false)
        return;

    goto_next((void *)exe_addr);
}

int main()
{
    platform_init();

    boot_flash_start_xip();
    LOG_I("sbl Boot start...\r\n");
    bool secure_mode = boot_io_read(MODE_PIN_SECURE);

    while (1) {
        boot_flow(secure_mode);
    }
    return 0;
}
