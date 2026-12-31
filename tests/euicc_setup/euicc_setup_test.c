/*
 * Copyright (c) 2026 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * What ipa_euicc_mem_rst() and ipa_add_init_eim_cfg() return for each answer of the eUICC (SGP.32 sections 5.9.4 and
 * 5.9.5, SGP.22 section 5.7.19).
 */

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <onomondo/ipa/ipad.h>
#include <onomondo/ipa/http.h>
#include <onomondo/ipa/scard.h>
#include <onomondo/ipa/utils.h>
#include "src/ipa/libipa/context.h"

static const char *card_answer; /* NULL: the eUICC does not answer */

int ipa_scard_transceive(void *scard_ctx, struct ipa_buf *res, const struct ipa_buf *req)
{
	static uint8_t answer[32];
	size_t len;
	uint8_t sw[2] = { 0x61, 0 };

	(void)scard_ctx;
	if (!card_answer)
		return -1;
	len = ipa_binary_from_hexstr(answer, sizeof(answer), card_answer);
	if (req->data[1] == 0xC0) { /* GET RESPONSE */
		ipa_buf_cpy(res, answer, len);
		sw[0] = 0x90;
	} else {
		assert(req->data[1] == 0xE2);
		sw[1] = len;
	}
	ipa_buf_cpy(res, sw, sizeof(sw));
	return 0;
}

/* Linked in with ipad.c, not called. */
void *ipa_scard_init(unsigned int reader_num)
{
	(void)reader_num;
	return NULL;
}

int ipa_scard_free(void *scard_ctx)
{
	(void)scard_ctx;
	return 0;
}

void *ipa_http_init(const char *cabundle, bool no_verif)
{
	(void)cabundle;
	(void)no_verif;
	return NULL;
}

struct ipa_buf *ipa_http_req(void *http_ctx, const struct ipa_buf *req, const char *url)
{
	(void)http_ctx;
	(void)req;
	(void)url;
	return NULL;
}

void ipa_http_close(void *http_ctx)
{
	(void)http_ctx;
}

void ipa_http_free(void *http_ctx)
{
	(void)http_ctx;
}

static struct ipa_config cfg;
static struct ipa_context ctx;
static int failures;

static void rc_is(const char *name, int rc, int want)
{
	if (rc == want)
		return;
	printf("%s: returned %d, expected %d\n", name, rc, want);
	failures++;
}

static void mem_rst(const char *name, const char *answer, int want)
{
	card_answer = answer;
	rc_is(name, ipa_euicc_mem_rst(&ctx, true, true, true, true, true), want);
}

static void add_init_eim(const char *name, const char *answer, int want)
{
	/* eimId eim1, counterValue 5, no eimFqdn */
	static const char eim_cfg[] = "BF570DA00B3009800465696D31830105";
	struct ipa_buf *buf = ipa_buf_alloc(sizeof(eim_cfg) / 2);

	buf->len = ipa_binary_from_hexstr(buf->data, buf->data_len, eim_cfg);
	card_answer = answer;
	rc_is(name, ipa_add_init_eim_cfg(&ctx, buf), want);
	IPA_FREE(buf);
}

int main(void)
{
	ctx.cfg = &cfg;

	/* resetResult, resetEimResult [1], resetAutoEnableConfigResult [2]; the last two only when asked for */
	mem_rst("reset ok", "BF3403020100", 0);
	mem_rst("reset, nothingToDelete", "BF3406020101820100", 0);
	mem_rst("reset, no eIM to delete", "BF3409020100810101820100", 0);
	mem_rst("reset, eimResetNotSupported", "BF3406020100810102", -EINVAL);
	mem_rst("reset, resetAECNotSupported", "BF3406020100820101", -EINVAL);
	mem_rst("reset, catBusy", "BF3403020105", -EINVAL);
	mem_rst("reset, no answer", NULL, -EINVAL);

	add_init_eim("AddInitialEim, addOk", "BF5704A0020500", 0);
	add_init_eim("AddInitialEim, associationToken", "BF5705A003840101", 0);
	add_init_eim("AddInitialEim, invalidAssociationToken", "BF5703810105", -EIO);
	add_init_eim("AddInitialEim, no answer", NULL, -EIO);

	/* the SGP.22 eUICC has a resetResult [0] only, the IoT eUICC emulation needs an eimFqdn */
	cfg.iot_euicc_emu_enabled = true;
	mem_rst("emulation, reset ok", "BF3403800100", 0);
	mem_rst("emulation, reset, nothingToDelete", "BF3403800101", 0);
	mem_rst("emulation, reset, catBusy", "BF3403800105", -EINVAL);
	add_init_eim("emulation, AddInitialEim without eimFqdn", NULL, -EIO);

	if (failures)
		return 1;
	printf("euicc_setup: ok\n");
	return 0;
}
