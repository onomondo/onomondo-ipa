/*
 * Copyright (c) 2026 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <string.h>
#include "tlv.h"

/*! Parse the tag and length at data; the value is not checked against len (it may still be arriving). A tag has 1 to 3
 *  octets, a 3-octet one reads as tag 0 (no RSP type has one). The length is definite (X.690 section 10.1): short form
 *  or 0x81 to 0x84; a non-minimal length is accepted.
 *  \param[out] tag the tag (may be NULL).
 *  \param[out] val_len length of the value.
 *  \returns header length (offset to the value part), 0 on error. */
size_t ipa_tlv_tl(const uint8_t *data, size_t len, uint16_t *tag, size_t *val_len)
{
	size_t h = 1, n, v;
	uint16_t t;

	if (len < 2) {
		return 0;
	}
	t = data[0];
	if ((t & 0x1f) == 0x1f) {
		/* every subsequent tag octet but the last has bit 8 set (X.690 section 8.1.2.4.2) */
		do {
			if (h == len || h == 3) {
				return 0;
			}
		} while (data[h++] & 0x80);
		t = h == 2 ? t << 8 | data[1] : 0;
	}
	if (h == len) {
		return 0;
	}
	v = data[h++];
	if (v & 0x80) {
		n = v & 0x7f;
		if (!n || n > 4 || n > len - h) {
			return 0;
		}
		for (v = 0; n--;) {
			v = v << 8 | data[h++];
		}
	}
	if (tag) {
		*tag = t;
	}
	*val_len = v;
	return h;
}

/*! Parse the TLV header at data and check that its value fits in len, so callers can add header and value lengths
 *  without overflow.
 *  \returns header length (offset to the value part), 0 on error. */
size_t ipa_tlv_hdr(const uint8_t *data, size_t len, uint16_t *tag, size_t *val_len)
{
	size_t h = ipa_tlv_tl(data, len, tag, val_len);

	return h && *val_len <= len - h ? h : 0;
}

/*! Strip a TLV envelope (if it is present) from a buffer.
 *  \param[inout] data the data to be stripped.
 *  \param[in] envelope_tag tag of the envelope. It is stripped only when it also spans the whole buffer: data without
 *             an envelope, such as a signature, may start with the same bytes.
 *  \returns new length of the data. */
int ipa_strip_tlv_envelope(uint8_t *data, size_t data_len, uint16_t envelope_tag)
{
	uint16_t tag;
	size_t val_len, hdr_len = ipa_tlv_hdr(data, data_len, &tag, &val_len);

	if (!hdr_len || tag != envelope_tag || hdr_len + val_len != data_len) {
		return data_len;
	}

	memmove(data, data + hdr_len, data_len - hdr_len);
	return data_len - hdr_len;
}
