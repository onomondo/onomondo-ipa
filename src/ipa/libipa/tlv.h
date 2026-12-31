/*
 * Copyright (c) 2026 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * BER-TLV headers of the RSP messages: definite lengths only (X.690 section 10.1), tags of 1 to 3 octets.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

size_t ipa_tlv_tl(const uint8_t *data, size_t len, uint16_t *tag, size_t *val_len);
size_t ipa_tlv_hdr(const uint8_t *data, size_t len, uint16_t *tag, size_t *val_len);
int ipa_strip_tlv_envelope(uint8_t *data, size_t data_len, uint16_t envelope_tag);
