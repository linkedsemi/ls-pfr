#pragma once

// #define TWPM_IRQ                11
// #define TWPM_IRQ      DT_IRQ_BY_NAME(DT_ALIAS(twpm), main, irq)
#define TWPM_IRQ_PRIO DT_IRQ_BY_NAME(DT_ALIAS(twpm), main, priority)

#define TWPM_REG_STATUS         0x00
#define TWPM_REG_STATUS_EXEC     (1 << 0)
#define TWPM_REG_STATUS_ABORT    (1 << 1)
#define TWPM_REG_STATUS_COMPLETE (1 << 2)
#define TWPM_REG_OP_TYPE        0x04
#define TWPM_REG_OP_TYPE_NOP     0x0
#define TWPM_REG_OP_TYPE_CMD     0x1
#define TWPM_REG_OP_TYPE_ILLEGAL 0xC
#define TWPM_REG_LOCALITY       0x08
#define TWPM_REG_BUF_SIZE       0x0C
#define TWPM_REG_COMPLETE       0x40

void twpm_init();
/** After TPM2_Startup: run TPM2_SelfTest(full) once to clear g_toTest before host probe. */
void twpm_prest_selftest(void);
int twpm_init_nv(void);
void twpm_init_unique(void);
void twpm_run_command(unsigned int requestSize, unsigned char *request,
		        unsigned int *responseSize, unsigned char **response);
