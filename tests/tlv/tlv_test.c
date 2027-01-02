/*
 * Copyright (c) 2026 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * Edge cases of the TLV header parser (src/ipa/libipa/tlv.c).
 */

#include <assert.h>
#include <stdio.h>
#include <onomondo/ipa/utils.h>
#include "tlv.h"

static void test_header(void)
{
	/* tag octets, length form, value fit */
	static const struct {
		uint8_t in[10];
		size_t len, hdr_len, val_len;
		uint16_t tag;
	} v[] = {
		{ { 0x5A, 0x00 }, 2, 2, 0, 0x5A },
		{ { 0x5A, 0x7F }, 2, 2, 0x7F, 0x5A },
		{ { 0xBF, 0x36, 0x81, 0x80 }, 4, 4, 0x80, 0xBF36 },
		{ { 0xBF, 0x7B, 0x82, 0x01, 0x00 }, 5, 5, 0x100, 0xBF7B },
		{ { 0xA1, 0x83, 0x01, 0x23, 0x45 }, 5, 5, 0x12345, 0xA1 },
		{ { 0x30, 0x84, 0x01, 0x02, 0x03, 0x04 }, 6, 6, 0x01020304, 0x30 },
		{ { 0x04, 0x81, 0x05 }, 3, 3, 5, 0x04 }, /* non-minimal length, accepted */
		{ { 0x9F, 0x81, 0x01, 0x02 }, 4, 4, 2, 0 }, /* 3-octet tag reads as 0 */
		{ { 0xBF, 0x81, 0x80, 0x01, 0x00 }, 5, 0, 0, 0 }, /* 4-octet tag */
		{ { 0x30, 0x80 }, 2, 0, 0, 0 }, /* indefinite length */
		{ { 0x30, 0x85, 1, 0, 0, 0, 0 }, 7, 0, 0, 0 }, /* 5 length octets */
		{ { 0x30, 0xFF }, 2, 0, 0, 0 },
		{ { 0x5A }, 1, 0, 0, 0 },
		{ { 0xBF, 0x36 }, 2, 0, 0, 0 }, /* no length octet */
		{ { 0xBF, 0x81 }, 2, 0, 0, 0 },
		{ { 0x5A, 0x82, 0x01 }, 3, 0, 0, 0 }, /* length octets truncated */
	};
	uint8_t bpp_hdr[] = { 0xBF, 0x36, 0x84, 0x00, 0x01, 0x00, 0x00 };
	size_t i, val_len, n;
	uint16_t tag;

	for (i = 0; i < IPA_ARRAY_SIZE(v); i++) {
		tag = 0xffff;
		n = ipa_tlv_tl(v[i].in, v[i].len, &tag, &val_len);
		assert(n == v[i].hdr_len);
		if (n) {
			assert(tag == v[i].tag && val_len == v[i].val_len);
		}
		/* tl takes a value that is not there yet, hdr does not */
		assert(ipa_tlv_hdr(v[i].in, v[i].len, NULL, &val_len) == (n && !v[i].val_len ? n : 0));
	}

	/* truncation at every byte of a header */
	for (n = 0; n < sizeof(bpp_hdr); n++) {
		assert(ipa_tlv_tl(bpp_hdr, n, &tag, &val_len) == 0);
	}
	assert(ipa_tlv_tl(bpp_hdr, sizeof(bpp_hdr), &tag, &val_len) == 7 && val_len == 0x10000 && tag == 0xBF36);
	assert(ipa_tlv_hdr(bpp_hdr, sizeof(bpp_hdr), &tag, &val_len) == 0);
}

static void test_strip(void)
{
	uint8_t sig[] = { 0x5F, 0x37, 0x02, 0xAA, 0xBB }, other[] = { 0x04, 0x02, 0xAA, 0xBB }, bad[] = { 0x5F };
	uint8_t raw[] = { 0x5F, 0x37, 0x02, 0xAA, 0xBB, 0xCC }; /* a signature without an envelope */

	assert(ipa_strip_tlv_envelope(other, sizeof(other), 0x5F37) == sizeof(other));
	assert(ipa_strip_tlv_envelope(bad, sizeof(bad), 0x5F37) == sizeof(bad));
	assert(ipa_strip_tlv_envelope(raw, sizeof(raw), 0x5F37) == sizeof(raw) && raw[0] == 0x5F);
	assert(ipa_strip_tlv_envelope(sig, sizeof(sig), 0x5F37) == 2 && sig[0] == 0xAA && sig[1] == 0xBB);
}

int main(void)
{
	test_header();
	test_strip();
	printf("tlv_test: ok\n");
	return 0;
}
