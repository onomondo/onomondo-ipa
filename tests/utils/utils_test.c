/*
 * Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * Author: Philipp Maier <pmaier@sysmocom.de> / sysmocom - s.f.m.c. GmbH
 */

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <onomondo/ipa/utils.h>
#include <onomondo/ipa/ipad.h>
#include "src/ipa/libipa/utils.h"
#include "src/ipa/libipa/context.h"
#include <GetEimPackageResponse.h>
#include <GeneralizedTime.h>

void ipa_tag_in_taglist_test(void)
{
	uint8_t _tag_list[] = { 0x80, 0xBF, 0x20, 0xBF, 0x22, 0x83, 0x84, 0xA5, 0xA6, 0x88, 0xA9, 0xBF, 0x2B };
	struct ipa_buf *tag_list;
	bool rc;

	tag_list = ipa_buf_alloc_data(sizeof(_tag_list), _tag_list);

	rc = ipa_tag_in_taglist(0x80, tag_list);
	assert(rc == true);
	rc = ipa_tag_in_taglist(0xBF20, tag_list);
	assert(rc == true);
	rc = ipa_tag_in_taglist(0xBF2B, tag_list);
	assert(rc == true);
	rc = ipa_tag_in_taglist(0xA5, tag_list);
	assert(rc == true);
	rc = ipa_tag_in_taglist(0x22, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xBF, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0x2B, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xA3, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0x81, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xFF, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0x00, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xBF23, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xBF00, tag_list);
	assert(rc == false);
	rc = ipa_tag_in_taglist(0xBFFF, tag_list);
	assert(rc == false);

	IPA_FREE(tag_list);
}

/* Only the complete nvstate loads, every truncation gives a fresh state (the sanitizer catches a read past the
 * blob). */
void nvstate_truncated_test(void)
{
	struct ipa_config cfg = { 0 };
	uint8_t eim_cfg[] = { 0xBF, 0x55, 0x00 };
	struct ipa_context *ctx = ipa_new_ctx(&cfg, NULL);
	struct ipa_buf *saved;
	struct ipa_buf *cut;
	size_t len;

	ctx->nvstate.iot_euicc_emu.association_token_counter = 7;
	ctx->nvstate.iot_euicc_emu.eim_cfg_ber = ipa_buf_alloc_data(sizeof(eim_cfg), eim_cfg);
	saved = ipa_free_ctx(ctx);

	for (len = 0; len <= saved->len; len++) {
		cut = ipa_buf_alloc_data(len, saved->data);
		ctx = ipa_new_ctx(&cfg, cut);
		if (len == saved->len) {
			assert(ctx->nvstate.iot_euicc_emu.association_token_counter == 7);
			assert(ctx->nvstate.iot_euicc_emu.eim_cfg_ber->len == sizeof(eim_cfg));
		} else {
			assert(ctx->nvstate.iot_euicc_emu.association_token_counter == 0);
			assert(!ctx->nvstate.iot_euicc_emu.eim_cfg_ber);
		}
		ipa_buf_free(ipa_free_ctx(ctx));
		ipa_buf_free(cut);
	}

	ipa_buf_free(saved);
}

void ipa_parse_btlv_hdr_test(void)
{
	/* short form: 5A len 0x10 */
	uint8_t _short_form[] = { 0x5A, 0x10, 0xAA };
	/* two-byte tag, long form 2 length bytes: BF36 len 0x1234 */
	uint8_t _long_form[] = { 0xBF, 0x36, 0x82, 0x12, 0x34, 0xAA };
	/* long form 3 length bytes: value length 0x012345 (> 64 KiB) */
	uint8_t _len3_form[] = { 0xA1, 0x83, 0x01, 0x23, 0x45, 0xAA };
	/* truncated: long form announcing 2 length bytes but only 1 present */
	uint8_t _truncated[] = { 0x5A, 0x82, 0x01 };
	/* cut off after the tag */
	uint8_t _tag_only[] = { 0x5A };
	uint8_t _tag2_only[] = { 0xBF, 0x36 };
	struct ipa_buf *buf;
	size_t len = 0;
	uint16_t tag = 0;

	buf = ipa_buf_alloc_data(sizeof(_short_form), _short_form);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 2);
	assert(tag == 0x5A && len == 0x10);
	IPA_FREE(buf);

	buf = ipa_buf_alloc_data(sizeof(_long_form), _long_form);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 5);
	assert(tag == 0xBF36 && len == 0x1234);
	IPA_FREE(buf);

	buf = ipa_buf_alloc_data(sizeof(_len3_form), _len3_form);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 5);
	assert(tag == 0xA1 && len == 0x012345);
	IPA_FREE(buf);

	buf = ipa_buf_alloc_data(sizeof(_truncated), _truncated);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 0);
	IPA_FREE(buf);

	buf = ipa_buf_alloc_data(sizeof(_tag_only), _tag_only);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 0);
	IPA_FREE(buf);

	buf = ipa_buf_alloc_data(sizeof(_tag2_only), _tag2_only);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 0);
	IPA_FREE(buf);

	/* short form upper bound: 0x7F is a legal one-byte length */
	uint8_t _short_max[] = { 0x5A, 0x7F, 0xAA };
	buf = ipa_buf_alloc_data(sizeof(_short_max), _short_max);
	assert(ipa_parse_btlv_hdr(&len, &tag, buf) == 2);
	assert(tag == 0x5A && len == 0x7F);
	IPA_FREE(buf);
}

/* An empty string from an ASN.1 struct may have no buffer */
void ipa_asn1c_consume_bytes_cb_test(void)
{
	struct ipa_buf *buf = NULL;

	assert(ipa_asn1c_consume_bytes_cb(NULL, 0, &buf) == 0 && !buf);
	assert(ipa_asn1c_consume_bytes_cb("ab", 2, &buf) == 0);
	assert(ipa_asn1c_consume_bytes_cb(NULL, 0, &buf) == 0);
	assert(buf->len == 2 && memcmp(buf->data, "ab", 2) == 0);
	IPA_FREE(buf);
}

/* An unknown element is skipped by its length. The messages are DER, so an indefinite one is refused: it would be skipped
 * by recursion, as deep as the peer nests it. */
void nested_unknown_test(void)
{
	/* [79] CHOICE { [102] unknown, with elements nested as deep as they go } */
	static uint8_t nested[200000] = { 0xbf, 0x4f, 0x83, 0x03, 0x0d, 0x3a, 0xbf, 0x66, 0x80 };
	void *st = NULL;
	size_t n;

	for (n = 9; n + 1 < sizeof(nested); n += 2) {
		nested[n] = 0x30;
		nested[n + 1] = 0x80;
	}
	assert(ber_decode(NULL, &asn_DEF_GetEimPackageResponse, &st, nested, sizeof(nested)).code == RC_FAIL);
	ASN_STRUCT_FREE(asn_DEF_GetEimPackageResponse, st);
}

/* A date in signed data is encoded as it was received, also in a form that DER does not allow */
static void date_as_stored_test(void)
{
	char date[] = "20990101010000+0100";
	GeneralizedTime_t t = { .buf = (uint8_t *)date, .size = sizeof(date) - 1 };
	struct ipa_buf *enc = NULL;

	assert(der_encode(&asn_DEF_GeneralizedTime, &t, ipa_asn1c_consume_bytes_cb, &enc).encoded == sizeof(date) + 1);
	assert(enc->data[0] == 0x18 && !memcmp(enc->data + 2, date, sizeof(date) - 1));
	IPA_FREE(enc);
}

int main(int argc, char **argv)
{
	ipa_tag_in_taglist_test();
	nvstate_truncated_test();
	nested_unknown_test();
	ipa_asn1c_consume_bytes_cb_test();
	ipa_parse_btlv_hdr_test();
	date_as_stored_test();
	return 0;
}

/* Stubs */
void *ipa_http_init(const char *cabundle, bool no_verif)
{
	return NULL;
}

struct ipa_buf *ipa_http_req(void *http_ctx, const struct ipa_buf *req, const char *url)
{
	return NULL;
}

void ipa_http_close(void *http_ctx)
{
	return;
}

void ipa_http_free(void *http_ctx)
{
	return;
}

void *ipa_scard_init(unsigned int reader_num)
{
	return NULL;
}

int ipa_scard_reset(void *scard_ctx)
{
	return 0;
}

int ipa_scard_atr(void *scard_ctx, struct ipa_buf *atr)
{
	return 0;
}

int ipa_scard_transceive(void *scard_ctx, struct ipa_buf *res, const struct ipa_buf *req)
{
	return 0;
}

int ipa_scard_free(void *scard_ctx)
{
	return 0;
}
