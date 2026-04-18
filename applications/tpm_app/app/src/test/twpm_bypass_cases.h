/* Auto-generated. Do not edit manually. */
#ifndef TWPM_BYPASS_CASES_H_
#define TWPM_BYPASS_CASES_H_

#include <stdint.h>

#define TWPM_BYPASS_MAX_ALLOWED_RC 4
struct twpm_bypass_case {
    const char *name;
    uint32_t command_code;
    const uint8_t *request;
    uint32_t request_len;
    uint32_t allowed_rc[TWPM_BYPASS_MAX_ALLOWED_RC];
    uint32_t allowed_rc_count;
};

static const uint8_t twpm_req_0[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x44, 0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_0 = {
    .name = "startup-clear-cold",
    .command_code = 0x00000144u,
    .request = twpm_req_0,
    .request_len = sizeof(twpm_req_0),
    .allowed_rc = {0x00000000u, 0x00000100u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 2u,
};

static const uint8_t twpm_req_1[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x42,
};

static const struct twpm_bypass_case twpm_case_1 = {
    .name = "tbl-incrementalselftest",
    .command_code = 0x00000142u,
    .request = twpm_req_1,
    .request_len = sizeof(twpm_req_1),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_2[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x76,
};

static const struct twpm_bypass_case twpm_case_2 = {
    .name = "tbl-startauthsession",
    .command_code = 0x00000176u,
    .request = twpm_req_2,
    .request_len = sizeof(twpm_req_2),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_3[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x80,
};

static const struct twpm_bypass_case twpm_case_3 = {
    .name = "tbl-policyrestart",
    .command_code = 0x00000180u,
    .request = twpm_req_3,
    .request_len = sizeof(twpm_req_3),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_4[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x53,
};

static const struct twpm_bypass_case twpm_case_4 = {
    .name = "tbl-create",
    .command_code = 0x00000153u,
    .request = twpm_req_4,
    .request_len = sizeof(twpm_req_4),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_5[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x57,
};

static const struct twpm_bypass_case twpm_case_5 = {
    .name = "tbl-load",
    .command_code = 0x00000157u,
    .request = twpm_req_5,
    .request_len = sizeof(twpm_req_5),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_6[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x67,
};

static const struct twpm_bypass_case twpm_case_6 = {
    .name = "tbl-loadexternal",
    .command_code = 0x00000167u,
    .request = twpm_req_6,
    .request_len = sizeof(twpm_req_6),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_7[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x73,
};

static const struct twpm_bypass_case twpm_case_7 = {
    .name = "tbl-readpublic",
    .command_code = 0x00000173u,
    .request = twpm_req_7,
    .request_len = sizeof(twpm_req_7),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_8[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x47,
};

static const struct twpm_bypass_case twpm_case_8 = {
    .name = "tbl-activatecredential",
    .command_code = 0x00000147u,
    .request = twpm_req_8,
    .request_len = sizeof(twpm_req_8),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_9[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x68,
};

static const struct twpm_bypass_case twpm_case_9 = {
    .name = "tbl-makecredential",
    .command_code = 0x00000168u,
    .request = twpm_req_9,
    .request_len = sizeof(twpm_req_9),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_10[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x5E,
};

static const struct twpm_bypass_case twpm_case_10 = {
    .name = "tbl-unseal",
    .command_code = 0x0000015Eu,
    .request = twpm_req_10,
    .request_len = sizeof(twpm_req_10),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_11[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x50,
};

static const struct twpm_bypass_case twpm_case_11 = {
    .name = "tbl-objectchangeauth",
    .command_code = 0x00000150u,
    .request = twpm_req_11,
    .request_len = sizeof(twpm_req_11),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_12[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x91,
};

static const struct twpm_bypass_case twpm_case_12 = {
    .name = "tbl-createloaded",
    .command_code = 0x00000191u,
    .request = twpm_req_12,
    .request_len = sizeof(twpm_req_12),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_13[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4B,
};

static const struct twpm_bypass_case twpm_case_13 = {
    .name = "tbl-duplicate",
    .command_code = 0x0000014Bu,
    .request = twpm_req_13,
    .request_len = sizeof(twpm_req_13),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_14[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x52,
};

static const struct twpm_bypass_case twpm_case_14 = {
    .name = "tbl-rewrap",
    .command_code = 0x00000152u,
    .request = twpm_req_14,
    .request_len = sizeof(twpm_req_14),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_15[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x56,
};

static const struct twpm_bypass_case twpm_case_15 = {
    .name = "tbl-import",
    .command_code = 0x00000156u,
    .request = twpm_req_15,
    .request_len = sizeof(twpm_req_15),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_16[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x74,
};

static const struct twpm_bypass_case twpm_case_16 = {
    .name = "tbl-rsa-encrypt",
    .command_code = 0x00000174u,
    .request = twpm_req_16,
    .request_len = sizeof(twpm_req_16),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_17[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x59,
};

static const struct twpm_bypass_case twpm_case_17 = {
    .name = "tbl-rsa-decrypt",
    .command_code = 0x00000159u,
    .request = twpm_req_17,
    .request_len = sizeof(twpm_req_17),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_18[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x63,
};

static const struct twpm_bypass_case twpm_case_18 = {
    .name = "tbl-ecdh-keygen",
    .command_code = 0x00000163u,
    .request = twpm_req_18,
    .request_len = sizeof(twpm_req_18),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_19[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x54,
};

static const struct twpm_bypass_case twpm_case_19 = {
    .name = "tbl-ecdh-zgen",
    .command_code = 0x00000154u,
    .request = twpm_req_19,
    .request_len = sizeof(twpm_req_19),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_20[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x78,
};

static const struct twpm_bypass_case twpm_case_20 = {
    .name = "tbl-ecc-parameters",
    .command_code = 0x00000178u,
    .request = twpm_req_20,
    .request_len = sizeof(twpm_req_20),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_21[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x44, 0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_21 = {
    .name = "startup-clear-repeat",
    .command_code = 0x00000144u,
    .request = twpm_req_21,
    .request_len = sizeof(twpm_req_21),
    .allowed_rc = {0x00000100u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 2u,
};

static const uint8_t twpm_req_22[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x44, 0x00, 0x01,
};

static const struct twpm_bypass_case twpm_case_22 = {
    .name = "startup-state",
    .command_code = 0x00000144u,
    .request = twpm_req_22,
    .request_len = sizeof(twpm_req_22),
    .allowed_rc = {0x00000000u, 0x00000100u, 0x00000184u, 0x00000000u},
    .allowed_rc_count = 3u,
};

static const uint8_t twpm_req_23[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x7C,
};

static const struct twpm_bypass_case twpm_case_23 = {
    .name = "get-test-result",
    .command_code = 0x0000017Cu,
    .request = twpm_req_23,
    .request_len = sizeof(twpm_req_23),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_24[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0B, 0x00, 0x00, 0x01, 0x43, 0x00,
};

static const struct twpm_bypass_case twpm_case_24 = {
    .name = "selftest-no",
    .command_code = 0x00000143u,
    .request = twpm_req_24,
    .request_len = sizeof(twpm_req_24),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_25[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0B, 0x00, 0x00, 0x01, 0x43, 0x01,
};

static const struct twpm_bypass_case twpm_case_25 = {
    .name = "selftest-yes",
    .command_code = 0x00000143u,
    .request = twpm_req_25,
    .request_len = sizeof(twpm_req_25),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_26[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x16, 0x00, 0x00, 0x01, 0x7A, 0x00, 0x00,
    0x00, 0x06, 0x00, 0x00, 0x01, 0x05, 0x00, 0x00, 0x00, 0x01,
};

static const struct twpm_bypass_case twpm_case_26 = {
    .name = "get-capability-manufacturer",
    .command_code = 0x0000017Au,
    .request = twpm_req_26,
    .request_len = sizeof(twpm_req_26),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_27[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x16, 0x00, 0x00, 0x01, 0x7A, 0x00, 0x00,
    0x00, 0x06, 0x00, 0x00, 0x01, 0x0B, 0x00, 0x00, 0x00, 0x01,
};

static const struct twpm_bypass_case twpm_case_27 = {
    .name = "get-capability-fw-ver-1",
    .command_code = 0x0000017Au,
    .request = twpm_req_27,
    .request_len = sizeof(twpm_req_27),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_28[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x16, 0x00, 0x00, 0x01, 0x7A, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08,
};

static const struct twpm_bypass_case twpm_case_28 = {
    .name = "get-capability-algs",
    .command_code = 0x0000017Au,
    .request = twpm_req_28,
    .request_len = sizeof(twpm_req_28),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_29[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x7B, 0x00, 0x08,
};

static const struct twpm_bypass_case twpm_case_29 = {
    .name = "get-random-8",
    .command_code = 0x0000017Bu,
    .request = twpm_req_29,
    .request_len = sizeof(twpm_req_29),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_30[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x7B, 0x00, 0x20,
};

static const struct twpm_bypass_case twpm_case_30 = {
    .name = "get-random-32-fragmented",
    .command_code = 0x0000017Bu,
    .request = twpm_req_30,
    .request_len = sizeof(twpm_req_30),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_31[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x01, 0x46, 0x00, 0x04,
    0x11, 0x22, 0x33, 0x44,
};

static const struct twpm_bypass_case twpm_case_31 = {
    .name = "stir-random-4bytes",
    .command_code = 0x00000146u,
    .request = twpm_req_31,
    .request_len = sizeof(twpm_req_31),
    .allowed_rc = {0x00000000u, 0x00000143u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 2u,
};

static const uint8_t twpm_req_32[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x81,
};

static const struct twpm_bypass_case twpm_case_32 = {
    .name = "read-clock",
    .command_code = 0x00000181u,
    .request = twpm_req_32,
    .request_len = sizeof(twpm_req_32),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_33[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x01, 0x82, 0x81, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_33 = {
    .name = "pcr-extend-invalid-handle",
    .command_code = 0x00000182u,
    .request = twpm_req_33,
    .request_len = sizeof(twpm_req_33),
    .allowed_rc = {0x0000018Bu, 0x00000184u, 0x00000195u, 0x00000000u},
    .allowed_rc_count = 3u,
};

static const uint8_t twpm_req_34[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x01, 0x7E, 0x00, 0x00,
    0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_34 = {
    .name = "pcr-read-empty-selection",
    .command_code = 0x0000017Eu,
    .request = twpm_req_34,
    .request_len = sizeof(twpm_req_34),
    .allowed_rc = {0x00000000u, 0x00000184u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 2u,
};

static const uint8_t twpm_req_35[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x01, 0x69, 0x40, 0x00,
    0x00, 0x01,
};

static const struct twpm_bypass_case twpm_case_35 = {
    .name = "nv-read-public-owner",
    .command_code = 0x00000169u,
    .request = twpm_req_35,
    .request_len = sizeof(twpm_req_35),
    .allowed_rc = {0x0000018Bu, 0x0000014Cu, 0x00000184u, 0x00000000u},
    .allowed_rc_count = 3u,
};

static const uint8_t twpm_req_36[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0xFF, 0xFF, 0xFF,
};

static const struct twpm_bypass_case twpm_case_36 = {
    .name = "unknown-command",
    .command_code = 0x00FFFFFFu,
    .request = twpm_req_36,
    .request_len = sizeof(twpm_req_36),
    .allowed_rc = {0x00000143u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_37[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x01, 0x7A,
};

static const struct twpm_bypass_case twpm_case_37 = {
    .name = "malformed-size-short-header",
    .command_code = 0x0000017Au,
    .request = twpm_req_37,
    .request_len = sizeof(twpm_req_37),
    .allowed_rc = {0x00000142u, 0x00000195u, 0x00000184u, 0x00000000u},
    .allowed_rc_count = 3u,
};

static const uint8_t twpm_req_38[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x45, 0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_38 = {
    .name = "shutdown-clear",
    .command_code = 0x00000145u,
    .request = twpm_req_38,
    .request_len = sizeof(twpm_req_38),
    .allowed_rc = {0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 1u,
};

static const uint8_t twpm_req_39[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x01, 0x44, 0x00, 0x00,
};

static const struct twpm_bypass_case twpm_case_39 = {
    .name = "startup-clear-after-shutdown",
    .command_code = 0x00000144u,
    .request = twpm_req_39,
    .request_len = sizeof(twpm_req_39),
    .allowed_rc = {0x00000000u, 0x00000100u, 0x00000000u, 0x00000000u},
    .allowed_rc_count = 2u,
};

static const uint8_t twpm_req_40[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x36,
};

static const struct twpm_bypass_case twpm_case_40 = {
    .name = "tbl-nv-extend",
    .command_code = 0x00000136u,
    .request = twpm_req_40,
    .request_len = sizeof(twpm_req_40),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_41[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x35,
};

static const struct twpm_bypass_case twpm_case_41 = {
    .name = "tbl-nv-setbits",
    .command_code = 0x00000135u,
    .request = twpm_req_41,
    .request_len = sizeof(twpm_req_41),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_42[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x38,
};

static const struct twpm_bypass_case twpm_case_42 = {
    .name = "tbl-nv-writelock",
    .command_code = 0x00000138u,
    .request = twpm_req_42,
    .request_len = sizeof(twpm_req_42),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_43[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x32,
};

static const struct twpm_bypass_case twpm_case_43 = {
    .name = "tbl-nv-globalwritelock",
    .command_code = 0x00000132u,
    .request = twpm_req_43,
    .request_len = sizeof(twpm_req_43),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_44[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4E,
};

static const struct twpm_bypass_case twpm_case_44 = {
    .name = "tbl-nv-read",
    .command_code = 0x0000014Eu,
    .request = twpm_req_44,
    .request_len = sizeof(twpm_req_44),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_45[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4F,
};

static const struct twpm_bypass_case twpm_case_45 = {
    .name = "tbl-nv-readlock",
    .command_code = 0x0000014Fu,
    .request = twpm_req_45,
    .request_len = sizeof(twpm_req_45),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_46[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3B,
};

static const struct twpm_bypass_case twpm_case_46 = {
    .name = "tbl-nv-changeauth",
    .command_code = 0x0000013Bu,
    .request = twpm_req_46,
    .request_len = sizeof(twpm_req_46),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_47[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x84,
};

static const struct twpm_bypass_case twpm_case_47 = {
    .name = "tbl-nv-certify",
    .command_code = 0x00000184u,
    .request = twpm_req_47,
    .request_len = sizeof(twpm_req_47),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_48[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x94,
};

static const struct twpm_bypass_case twpm_case_48 = {
    .name = "tbl-ac-getcapability",
    .command_code = 0x00000194u,
    .request = twpm_req_48,
    .request_len = sizeof(twpm_req_48),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_49[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x95,
};

static const struct twpm_bypass_case twpm_case_49 = {
    .name = "tbl-ac-send",
    .command_code = 0x00000195u,
    .request = twpm_req_49,
    .request_len = sizeof(twpm_req_49),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_50[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x96,
};

static const struct twpm_bypass_case twpm_case_50 = {
    .name = "tbl-policy-ac-send",
    .command_code = 0x00000196u,
    .request = twpm_req_50,
    .request_len = sizeof(twpm_req_50),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_51[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2F,
};

static const struct twpm_bypass_case twpm_case_51 = {
    .name = "tbl-fieldupgradestart",
    .command_code = 0x0000012Fu,
    .request = twpm_req_51,
    .request_len = sizeof(twpm_req_51),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_52[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x41,
};

static const struct twpm_bypass_case twpm_case_52 = {
    .name = "tbl-fieldupgradedata",
    .command_code = 0x00000141u,
    .request = twpm_req_52,
    .request_len = sizeof(twpm_req_52),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_53[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x79,
};

static const struct twpm_bypass_case twpm_case_53 = {
    .name = "tbl-firmwareread",
    .command_code = 0x00000179u,
    .request = twpm_req_53,
    .request_len = sizeof(twpm_req_53),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_54[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x62,
};

static const struct twpm_bypass_case twpm_case_54 = {
    .name = "tbl-contextsave",
    .command_code = 0x00000162u,
    .request = twpm_req_54,
    .request_len = sizeof(twpm_req_54),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_55[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x61,
};

static const struct twpm_bypass_case twpm_case_55 = {
    .name = "tbl-contextload",
    .command_code = 0x00000161u,
    .request = twpm_req_55,
    .request_len = sizeof(twpm_req_55),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_56[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x65,
};

static const struct twpm_bypass_case twpm_case_56 = {
    .name = "tbl-flushcontext",
    .command_code = 0x00000165u,
    .request = twpm_req_56,
    .request_len = sizeof(twpm_req_56),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_57[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x20,
};

static const struct twpm_bypass_case twpm_case_57 = {
    .name = "tbl-evictcontrol",
    .command_code = 0x00000120u,
    .request = twpm_req_57,
    .request_len = sizeof(twpm_req_57),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_58[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x28,
};

static const struct twpm_bypass_case twpm_case_58 = {
    .name = "tbl-clockset",
    .command_code = 0x00000128u,
    .request = twpm_req_58,
    .request_len = sizeof(twpm_req_58),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_59[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x30,
};

static const struct twpm_bypass_case twpm_case_59 = {
    .name = "tbl-clockrateadjust",
    .command_code = 0x00000130u,
    .request = twpm_req_59,
    .request_len = sizeof(twpm_req_59),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_60[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8A,
};

static const struct twpm_bypass_case twpm_case_60 = {
    .name = "tbl-testparms",
    .command_code = 0x0000018Au,
    .request = twpm_req_60,
    .request_len = sizeof(twpm_req_60),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_61[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2A,
};

static const struct twpm_bypass_case twpm_case_61 = {
    .name = "tbl-nv-definespace",
    .command_code = 0x0000012Au,
    .request = twpm_req_61,
    .request_len = sizeof(twpm_req_61),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_62[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x22,
};

static const struct twpm_bypass_case twpm_case_62 = {
    .name = "tbl-nv-undefinespace",
    .command_code = 0x00000122u,
    .request = twpm_req_62,
    .request_len = sizeof(twpm_req_62),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_63[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x1F,
};

static const struct twpm_bypass_case twpm_case_63 = {
    .name = "tbl-nv-undefinespacespecial",
    .command_code = 0x0000011Fu,
    .request = twpm_req_63,
    .request_len = sizeof(twpm_req_63),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_64[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x37,
};

static const struct twpm_bypass_case twpm_case_64 = {
    .name = "tbl-nv-write",
    .command_code = 0x00000137u,
    .request = twpm_req_64,
    .request_len = sizeof(twpm_req_64),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_65[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x34,
};

static const struct twpm_bypass_case twpm_case_65 = {
    .name = "tbl-nv-increment",
    .command_code = 0x00000134u,
    .request = twpm_req_65,
    .request_len = sizeof(twpm_req_65),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_66[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8F,
};

static const struct twpm_bypass_case twpm_case_66 = {
    .name = "tbl-policynvwritten",
    .command_code = 0x0000018Fu,
    .request = twpm_req_66,
    .request_len = sizeof(twpm_req_66),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_67[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x90,
};

static const struct twpm_bypass_case twpm_case_67 = {
    .name = "tbl-policytemplate",
    .command_code = 0x00000190u,
    .request = twpm_req_67,
    .request_len = sizeof(twpm_req_67),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_68[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x92,
};

static const struct twpm_bypass_case twpm_case_68 = {
    .name = "tbl-policyauthorizenv",
    .command_code = 0x00000192u,
    .request = twpm_req_68,
    .request_len = sizeof(twpm_req_68),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_69[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x31,
};

static const struct twpm_bypass_case twpm_case_69 = {
    .name = "tbl-createprimary",
    .command_code = 0x00000131u,
    .request = twpm_req_69,
    .request_len = sizeof(twpm_req_69),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_70[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x21,
};

static const struct twpm_bypass_case twpm_case_70 = {
    .name = "tbl-hierarchycontrol",
    .command_code = 0x00000121u,
    .request = twpm_req_70,
    .request_len = sizeof(twpm_req_70),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_71[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2E,
};

static const struct twpm_bypass_case twpm_case_71 = {
    .name = "tbl-setprimarypolicy",
    .command_code = 0x0000012Eu,
    .request = twpm_req_71,
    .request_len = sizeof(twpm_req_71),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_72[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x25,
};

static const struct twpm_bypass_case twpm_case_72 = {
    .name = "tbl-changepps",
    .command_code = 0x00000125u,
    .request = twpm_req_72,
    .request_len = sizeof(twpm_req_72),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_73[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x24,
};

static const struct twpm_bypass_case twpm_case_73 = {
    .name = "tbl-changeeps",
    .command_code = 0x00000124u,
    .request = twpm_req_73,
    .request_len = sizeof(twpm_req_73),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_74[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x26,
};

static const struct twpm_bypass_case twpm_case_74 = {
    .name = "tbl-clear",
    .command_code = 0x00000126u,
    .request = twpm_req_74,
    .request_len = sizeof(twpm_req_74),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_75[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x27,
};

static const struct twpm_bypass_case twpm_case_75 = {
    .name = "tbl-clearcontrol",
    .command_code = 0x00000127u,
    .request = twpm_req_75,
    .request_len = sizeof(twpm_req_75),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_76[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x29,
};

static const struct twpm_bypass_case twpm_case_76 = {
    .name = "tbl-hierarchychangeauth",
    .command_code = 0x00000129u,
    .request = twpm_req_76,
    .request_len = sizeof(twpm_req_76),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_77[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x39,
};

static const struct twpm_bypass_case twpm_case_77 = {
    .name = "tbl-dictionaryattacklockreset",
    .command_code = 0x00000139u,
    .request = twpm_req_77,
    .request_len = sizeof(twpm_req_77),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_78[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3A,
};

static const struct twpm_bypass_case twpm_case_78 = {
    .name = "tbl-dictionaryattackparameters",
    .command_code = 0x0000013Au,
    .request = twpm_req_78,
    .request_len = sizeof(twpm_req_78),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_79[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2D,
};

static const struct twpm_bypass_case twpm_case_79 = {
    .name = "tbl-pp-commands",
    .command_code = 0x0000012Du,
    .request = twpm_req_79,
    .request_len = sizeof(twpm_req_79),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_80[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3F,
};

static const struct twpm_bypass_case twpm_case_80 = {
    .name = "tbl-setalgorithmset",
    .command_code = 0x0000013Fu,
    .request = twpm_req_80,
    .request_len = sizeof(twpm_req_80),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_81[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x72,
};

static const struct twpm_bypass_case twpm_case_81 = {
    .name = "tbl-policyticket",
    .command_code = 0x00000172u,
    .request = twpm_req_81,
    .request_len = sizeof(twpm_req_81),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_82[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x71,
};

static const struct twpm_bypass_case twpm_case_82 = {
    .name = "tbl-policyor",
    .command_code = 0x00000171u,
    .request = twpm_req_82,
    .request_len = sizeof(twpm_req_82),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_83[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x7F,
};

static const struct twpm_bypass_case twpm_case_83 = {
    .name = "tbl-policypcr",
    .command_code = 0x0000017Fu,
    .request = twpm_req_83,
    .request_len = sizeof(twpm_req_83),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_84[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6F,
};

static const struct twpm_bypass_case twpm_case_84 = {
    .name = "tbl-policylocality",
    .command_code = 0x0000016Fu,
    .request = twpm_req_84,
    .request_len = sizeof(twpm_req_84),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_85[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x49,
};

static const struct twpm_bypass_case twpm_case_85 = {
    .name = "tbl-policynv",
    .command_code = 0x00000149u,
    .request = twpm_req_85,
    .request_len = sizeof(twpm_req_85),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_86[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6D,
};

static const struct twpm_bypass_case twpm_case_86 = {
    .name = "tbl-policycountertimer",
    .command_code = 0x0000016Du,
    .request = twpm_req_86,
    .request_len = sizeof(twpm_req_86),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_87[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6C,
};

static const struct twpm_bypass_case twpm_case_87 = {
    .name = "tbl-policycommandcode",
    .command_code = 0x0000016Cu,
    .request = twpm_req_87,
    .request_len = sizeof(twpm_req_87),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_88[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x87,
};

static const struct twpm_bypass_case twpm_case_88 = {
    .name = "tbl-policyphysicalpresence",
    .command_code = 0x00000187u,
    .request = twpm_req_88,
    .request_len = sizeof(twpm_req_88),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_89[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6E,
};

static const struct twpm_bypass_case twpm_case_89 = {
    .name = "tbl-policycphash",
    .command_code = 0x0000016Eu,
    .request = twpm_req_89,
    .request_len = sizeof(twpm_req_89),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_90[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x70,
};

static const struct twpm_bypass_case twpm_case_90 = {
    .name = "tbl-policynamehash",
    .command_code = 0x00000170u,
    .request = twpm_req_90,
    .request_len = sizeof(twpm_req_90),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_91[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x88,
};

static const struct twpm_bypass_case twpm_case_91 = {
    .name = "tbl-policyduplicationselect",
    .command_code = 0x00000188u,
    .request = twpm_req_91,
    .request_len = sizeof(twpm_req_91),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_92[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6A,
};

static const struct twpm_bypass_case twpm_case_92 = {
    .name = "tbl-policyauthorize",
    .command_code = 0x0000016Au,
    .request = twpm_req_92,
    .request_len = sizeof(twpm_req_92),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_93[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x6B,
};

static const struct twpm_bypass_case twpm_case_93 = {
    .name = "tbl-policyauthvalue",
    .command_code = 0x0000016Bu,
    .request = twpm_req_93,
    .request_len = sizeof(twpm_req_93),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_94[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8C,
};

static const struct twpm_bypass_case twpm_case_94 = {
    .name = "tbl-policypassword",
    .command_code = 0x0000018Cu,
    .request = twpm_req_94,
    .request_len = sizeof(twpm_req_94),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_95[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x89,
};

static const struct twpm_bypass_case twpm_case_95 = {
    .name = "tbl-policygetdigest",
    .command_code = 0x00000189u,
    .request = twpm_req_95,
    .request_len = sizeof(twpm_req_95),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_96[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4D,
};

static const struct twpm_bypass_case twpm_case_96 = {
    .name = "tbl-getsessionauditdigest",
    .command_code = 0x0000014Du,
    .request = twpm_req_96,
    .request_len = sizeof(twpm_req_96),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_97[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x33,
};

static const struct twpm_bypass_case twpm_case_97 = {
    .name = "tbl-getcommandauditdigest",
    .command_code = 0x00000133u,
    .request = twpm_req_97,
    .request_len = sizeof(twpm_req_97),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_98[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4C,
};

static const struct twpm_bypass_case twpm_case_98 = {
    .name = "tbl-gettime",
    .command_code = 0x0000014Cu,
    .request = twpm_req_98,
    .request_len = sizeof(twpm_req_98),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_99[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8B,
};

static const struct twpm_bypass_case twpm_case_99 = {
    .name = "tbl-commit",
    .command_code = 0x0000018Bu,
    .request = twpm_req_99,
    .request_len = sizeof(twpm_req_99),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_100[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8E,
};

static const struct twpm_bypass_case twpm_case_100 = {
    .name = "tbl-ecc-ephemeral",
    .command_code = 0x0000018Eu,
    .request = twpm_req_100,
    .request_len = sizeof(twpm_req_100),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_101[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x77,
};

static const struct twpm_bypass_case twpm_case_101 = {
    .name = "tbl-verifysignature",
    .command_code = 0x00000177u,
    .request = twpm_req_101,
    .request_len = sizeof(twpm_req_101),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_102[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x5D,
};

static const struct twpm_bypass_case twpm_case_102 = {
    .name = "tbl-sign",
    .command_code = 0x0000015Du,
    .request = twpm_req_102,
    .request_len = sizeof(twpm_req_102),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_103[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x40,
};

static const struct twpm_bypass_case twpm_case_103 = {
    .name = "tbl-commandcodeauditstatus",
    .command_code = 0x00000140u,
    .request = twpm_req_103,
    .request_len = sizeof(twpm_req_103),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_104[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3C,
};

static const struct twpm_bypass_case twpm_case_104 = {
    .name = "tbl-pcr-event",
    .command_code = 0x0000013Cu,
    .request = twpm_req_104,
    .request_len = sizeof(twpm_req_104),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_105[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2B,
};

static const struct twpm_bypass_case twpm_case_105 = {
    .name = "tbl-pcr-allocate",
    .command_code = 0x0000012Bu,
    .request = twpm_req_105,
    .request_len = sizeof(twpm_req_105),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_106[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x2C,
};

static const struct twpm_bypass_case twpm_case_106 = {
    .name = "tbl-pcr-setauthpolicy",
    .command_code = 0x0000012Cu,
    .request = twpm_req_106,
    .request_len = sizeof(twpm_req_106),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_107[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x83,
};

static const struct twpm_bypass_case twpm_case_107 = {
    .name = "tbl-pcr-setauthvalue",
    .command_code = 0x00000183u,
    .request = twpm_req_107,
    .request_len = sizeof(twpm_req_107),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_108[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3D,
};

static const struct twpm_bypass_case twpm_case_108 = {
    .name = "tbl-pcr-reset",
    .command_code = 0x0000013Du,
    .request = twpm_req_108,
    .request_len = sizeof(twpm_req_108),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_109[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x60,
};

static const struct twpm_bypass_case twpm_case_109 = {
    .name = "tbl-policysigned",
    .command_code = 0x00000160u,
    .request = twpm_req_109,
    .request_len = sizeof(twpm_req_109),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_110[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x51,
};

static const struct twpm_bypass_case twpm_case_110 = {
    .name = "tbl-policysecret",
    .command_code = 0x00000151u,
    .request = twpm_req_110,
    .request_len = sizeof(twpm_req_110),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_111[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x8D,
};

static const struct twpm_bypass_case twpm_case_111 = {
    .name = "tbl-zgen-2phase",
    .command_code = 0x0000018Du,
    .request = twpm_req_111,
    .request_len = sizeof(twpm_req_111),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_112[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x64,
};

static const struct twpm_bypass_case twpm_case_112 = {
    .name = "tbl-encryptdecrypt",
    .command_code = 0x00000164u,
    .request = twpm_req_112,
    .request_len = sizeof(twpm_req_112),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_113[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x93,
};

static const struct twpm_bypass_case twpm_case_113 = {
    .name = "tbl-encryptdecrypt2",
    .command_code = 0x00000193u,
    .request = twpm_req_113,
    .request_len = sizeof(twpm_req_113),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_114[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x7D,
};

static const struct twpm_bypass_case twpm_case_114 = {
    .name = "tbl-hash",
    .command_code = 0x0000017Du,
    .request = twpm_req_114,
    .request_len = sizeof(twpm_req_114),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_115[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x55,
};

static const struct twpm_bypass_case twpm_case_115 = {
    .name = "tbl-hmac",
    .command_code = 0x00000155u,
    .request = twpm_req_115,
    .request_len = sizeof(twpm_req_115),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_116[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x55,
};

static const struct twpm_bypass_case twpm_case_116 = {
    .name = "tbl-mac",
    .command_code = 0x00000155u,
    .request = twpm_req_116,
    .request_len = sizeof(twpm_req_116),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_117[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x5B,
};

static const struct twpm_bypass_case twpm_case_117 = {
    .name = "tbl-hmac-start",
    .command_code = 0x0000015Bu,
    .request = twpm_req_117,
    .request_len = sizeof(twpm_req_117),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_118[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x5B,
};

static const struct twpm_bypass_case twpm_case_118 = {
    .name = "tbl-mac-start",
    .command_code = 0x0000015Bu,
    .request = twpm_req_118,
    .request_len = sizeof(twpm_req_118),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_119[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x86,
};

static const struct twpm_bypass_case twpm_case_119 = {
    .name = "tbl-hashsequencestart",
    .command_code = 0x00000186u,
    .request = twpm_req_119,
    .request_len = sizeof(twpm_req_119),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_120[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x5C,
};

static const struct twpm_bypass_case twpm_case_120 = {
    .name = "tbl-sequenceupdate",
    .command_code = 0x0000015Cu,
    .request = twpm_req_120,
    .request_len = sizeof(twpm_req_120),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_121[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x3E,
};

static const struct twpm_bypass_case twpm_case_121 = {
    .name = "tbl-sequencecomplete",
    .command_code = 0x0000013Eu,
    .request = twpm_req_121,
    .request_len = sizeof(twpm_req_121),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_122[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x85,
};

static const struct twpm_bypass_case twpm_case_122 = {
    .name = "tbl-eventsequencecomplete",
    .command_code = 0x00000185u,
    .request = twpm_req_122,
    .request_len = sizeof(twpm_req_122),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_123[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x48,
};

static const struct twpm_bypass_case twpm_case_123 = {
    .name = "tbl-certify",
    .command_code = 0x00000148u,
    .request = twpm_req_123,
    .request_len = sizeof(twpm_req_123),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_124[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x4A,
};

static const struct twpm_bypass_case twpm_case_124 = {
    .name = "tbl-certifycreation",
    .command_code = 0x0000014Au,
    .request = twpm_req_124,
    .request_len = sizeof(twpm_req_124),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const uint8_t twpm_req_125[] = {
    0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x58,
};

static const struct twpm_bypass_case twpm_case_125 = {
    .name = "tbl-quote",
    .command_code = 0x00000158u,
    .request = twpm_req_125,
    .request_len = sizeof(twpm_req_125),
    .allowed_rc = {0x00000143u, 0x00000142u, 0x000001DAu, 0x0000019Au},
    .allowed_rc_count = 4u,
};

static const struct twpm_bypass_case *const twpm_bypass_cases[] = {
    &twpm_case_0,
    &twpm_case_1,
    &twpm_case_2,
    &twpm_case_3,
    &twpm_case_4,
    &twpm_case_5,
    &twpm_case_6,
    &twpm_case_7,
    &twpm_case_8,
    &twpm_case_9,
    &twpm_case_10,
    &twpm_case_11,
    &twpm_case_12,
    &twpm_case_13,
    &twpm_case_14,
    &twpm_case_15,
    &twpm_case_16,
    &twpm_case_17,
    &twpm_case_18,
    &twpm_case_19,
    &twpm_case_20,
    &twpm_case_21,
    &twpm_case_22,
    &twpm_case_23,
    &twpm_case_24,
    &twpm_case_25,
    &twpm_case_26,
    &twpm_case_27,
    &twpm_case_28,
    &twpm_case_29,
    &twpm_case_30,
    &twpm_case_31,
    &twpm_case_32,
    &twpm_case_33,
    &twpm_case_34,
    &twpm_case_35,
    &twpm_case_36,
    &twpm_case_37,
    &twpm_case_38,
    &twpm_case_39,
    &twpm_case_40,
    &twpm_case_41,
    &twpm_case_42,
    &twpm_case_43,
    &twpm_case_44,
    &twpm_case_45,
    &twpm_case_46,
    &twpm_case_47,
    &twpm_case_48,
    &twpm_case_49,
    &twpm_case_50,
    &twpm_case_51,
    &twpm_case_52,
    &twpm_case_53,
    &twpm_case_54,
    &twpm_case_55,
    &twpm_case_56,
    &twpm_case_57,
    &twpm_case_58,
    &twpm_case_59,
    &twpm_case_60,
    &twpm_case_61,
    &twpm_case_62,
    &twpm_case_63,
    &twpm_case_64,
    &twpm_case_65,
    &twpm_case_66,
    &twpm_case_67,
    &twpm_case_68,
    &twpm_case_69,
    &twpm_case_70,
    &twpm_case_71,
    &twpm_case_72,
    &twpm_case_73,
    &twpm_case_74,
    &twpm_case_75,
    &twpm_case_76,
    &twpm_case_77,
    &twpm_case_78,
    &twpm_case_79,
    &twpm_case_80,
    &twpm_case_81,
    &twpm_case_82,
    &twpm_case_83,
    &twpm_case_84,
    &twpm_case_85,
    &twpm_case_86,
    &twpm_case_87,
    &twpm_case_88,
    &twpm_case_89,
    &twpm_case_90,
    &twpm_case_91,
    &twpm_case_92,
    &twpm_case_93,
    &twpm_case_94,
    &twpm_case_95,
    &twpm_case_96,
    &twpm_case_97,
    &twpm_case_98,
    &twpm_case_99,
    &twpm_case_100,
    &twpm_case_101,
    &twpm_case_102,
    &twpm_case_103,
    &twpm_case_104,
    &twpm_case_105,
    &twpm_case_106,
    &twpm_case_107,
    &twpm_case_108,
    &twpm_case_109,
    &twpm_case_110,
    &twpm_case_111,
    &twpm_case_112,
    &twpm_case_113,
    &twpm_case_114,
    &twpm_case_115,
    &twpm_case_116,
    &twpm_case_117,
    &twpm_case_118,
    &twpm_case_119,
    &twpm_case_120,
    &twpm_case_121,
    &twpm_case_122,
    &twpm_case_123,
    &twpm_case_124,
    &twpm_case_125,
};

static const uint32_t twpm_bypass_case_count = (uint32_t)(sizeof(twpm_bypass_cases) / sizeof(twpm_bypass_cases[0]));

#endif /* TWPM_BYPASS_CASES_H_ */
