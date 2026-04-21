#include <stdint.h>
#include <stddef.h>
#include <zephyr/kernel.h>

struct spdm_context {
	int dummy;
};

struct spdm_context *find_spdm_context(uint8_t bus, uint8_t src_eid)
{
	ARG_UNUSED(bus);
	ARG_UNUSED(src_eid);
	return NULL;
}

int handle_spdm_mctp_message(void *context, void *buffer, size_t *length, uint32_t *session_id)
{
	ARG_UNUSED(context);
	ARG_UNUSED(buffer);
	ARG_UNUSED(length);
	ARG_UNUSED(session_id);
	return -1;
}

int decrypt_secure_content(void *context, void *buffer, size_t *length, uint32_t *session_id)
{
	ARG_UNUSED(context);
	ARG_UNUSED(buffer);
	ARG_UNUSED(length);
	ARG_UNUSED(session_id);
	return -1;
}

int encrypt_secure_content(void *context, uint8_t *rsp_hdr, uint8_t *rsp_body, size_t rsp_body_len,
			   void *buffer, size_t *length, uint32_t *session_id)
{
	ARG_UNUSED(context);
	ARG_UNUSED(rsp_hdr);
	ARG_UNUSED(rsp_body);
	ARG_UNUSED(rsp_body_len);
	ARG_UNUSED(buffer);
	ARG_UNUSED(length);
	ARG_UNUSED(session_id);
	return -1;
}
