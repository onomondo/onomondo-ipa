/*
 * Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ipa_buf;

/* This is the initial buffer size. The HTTP client will automatically re-alloc more memory if needed. */
#define IPA_LEN_HTTP_RESPONSE_BUF 512 /* bytes */

void *ipa_http_init(const char *cabundle, bool no_verif);

/* Returns the response body, NULL on failure. When it fails although the eIM was reached, the port sets errno to EPROTO,
 * so that libipa can tell other failures from a lack of connectivity (SGP.32, section 3.3.2). Reached means that the
 * connection to the eIM stood, with TLS the TLS connection, so that the request could be sent: an HTTP error, a body that
 * breaks off or is too large, a connection that ends without an answer. Two more say nothing about the connectivity:
 * ENOMEM for a lack of memory before that, and ECANCELED when the port did not try, for example because the application
 * has turned the radio off. */
struct ipa_buf *ipa_http_req(void *http_ctx, const struct ipa_buf *req, const char *url);

/* Waits between two attempts to reach the eIM (see ipa_config.esipa_req_retries). The library's own build has a default
 * that calls sleep(); a firmware that compiles the sources itself provides it like the other functions here. */
void ipa_sleep(unsigned int seconds);

void ipa_http_close(void *http_ctx);
void ipa_http_free(void *http_ctx);

#ifdef __cplusplus
}
#endif
