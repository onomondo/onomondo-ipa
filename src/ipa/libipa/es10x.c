/*
 * Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * Author: Philipp Maier <pmaier@sysmocom.de> / sysmocom - s.f.m.c. GmbH
 */

#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <onomondo/ipa/ipad.h>
#include <onomondo/ipa/log.h>
#include <asn_application.h>
#include "es10x.h"
#include "context.h"
#include "utils.h"
#include "euicc.h"
#include <onomondo/ipa/mem.h>

/*! Decode an ASN.1 encoded eUICC response.
 *  \param[in] td pointer to asn_TYPE_descriptor.
 *  \param[in] es10x_res_encoded pointer to ipa_buf that contains the encoded message.
 *  \param[in] function_name name of the ES10x function (for log messages).
 *  \returns pointer newly allocated ASN.1 struct that contains the decoded message, NULL on error. */
void *ipa_es10x_res_dec(const struct asn_TYPE_descriptor_s *td, const struct ipa_buf *es10x_res_encoded,
			const char *function_name)
{
	asn_dec_rval_t rc;
	void *es10x_res_decoded = NULL;

	assert(es10x_res_encoded);

	IPA_LOGP_ES10X(function_name, LDEBUG, "ES10x message received from eUICC:\n");
	if (IPA_LOG_ENABLED(LDEBUG))
		ipa_buf_hexdump_multiline(es10x_res_encoded, 64, 1, SES10X, LDEBUG);

	rc = ber_decode(0, td, (void **)&es10x_res_decoded, es10x_res_encoded->data, es10x_res_encoded->len);
	if (rc.code != RC_OK) {
		if (rc.code == RC_FAIL) {
			IPA_LOGP_ES10X(function_name, LERROR,
				       "cannot decode eUICC response! (invalid ASN.1 encoded data)\n");
		} else if (rc.code == RC_WMORE) {
			IPA_LOGP_ES10X(function_name, LERROR,
				       "cannot decode eUICC response! (message seems to be truncated)\n");
		} else {
			IPA_LOGP_ES10X(function_name, LERROR, "cannot decode eUICC response! (unknown cause)\n");
		}

		IPA_LOGP_ES10X(function_name, LDEBUG, "the following (incomplete) data was decoded:\n");
		ipa_asn1c_dump(td, es10x_res_decoded, 1, SES10X, LERROR);

		ASN_STRUCT_FREE(*td, es10x_res_decoded);
		return NULL;
	}

	IPA_LOGP(SES10X, LDEBUG, " decoded ASN.1:\n");
	ipa_asn1c_dump(td, es10x_res_decoded, 1, SES10X, LDEBUG);

	return es10x_res_decoded;
}

/*! Encode an ASN.1 struct that contains an eUICC request.
 *  \param[in] td pointer to asn_TYPE_descriptor.
 *  \param[in] es10x_req_decoded pointer to ASN.1 struct that contains the eUICC request.
 *  \param[in] function_name name of the ES10x function (for log messages).
 *  \returns pointer newly allocated ipa_buf that contains the encoded message, NULL on error. */
struct ipa_buf *ipa_es10x_req_enc(const struct asn_TYPE_descriptor_s *td, const void *es10x_req_decoded,
				  const char *function_name)
{
	struct ipa_buf *es10x_req_encoded = NULL;

	IPA_LOGP_ES10X(function_name, LDEBUG, "ES10x message that will be sent to eUICC:\n");
	ipa_asn1c_dump(td, es10x_req_decoded, 1, SES10X, LDEBUG);

	if (ipa_asn1c_der_encode(td, es10x_req_decoded, &es10x_req_encoded) != 0) {
		IPA_LOGP_ES10X(function_name, LERROR, "cannot encode eUICC request!\n");
		IPA_FREE(es10x_req_encoded);
		return NULL;
	}

	IPA_LOGP(SES10X, LDEBUG, " encoded ASN.1:\n");
	if (IPA_LOG_ENABLED(LDEBUG))
		ipa_buf_hexdump_multiline(es10x_req_encoded, 64, 1, SES10X, LDEBUG);

	return es10x_req_encoded;
}

/*! Log the result code of an ES10x function (all result enums use 0 for "ok").
 *  \param[in] function_name name of the ES10x function (for log messages).
 *  \param[in] flags 0 or IPA_ES10X_ERR.
 *  \param[in] rc result or error code.
 *  \param[in] map code to name map. */
void ipa_es10x_log_result(const char *function_name, int flags, long rc, const struct num_str_map *map)
{
	const bool ok = rc == 0 && !(flags & IPA_ES10X_ERR);

	IPA_LOGP_ES10X(function_name, ok ? LINFO : LERROR, "function %s %ld=%s!\n",
		       ok ? "succeeded with status code" : "failed with error code", rc,
		       ipa_str_from_num(map, rc, "(unknown)"));
}

static struct ipa_buf *transceive(struct ipa_context *ctx, struct ipa_buf *req, const char *function_name)
{
	struct ipa_buf *res = ipa_euicc_transceive_es10x(ctx, req);

	IPA_FREE(req);
	if (!res)
		IPA_LOGP_ES10X(function_name, LERROR, "no ES10x response\n");
	return res;
}

/*! Encode an ES10x request and exchange it with the eUICC.
 *  \param[inout] ctx pointer to IPA context.
 *  \param[in] td asn1c type descriptor of the request.
 *  \param[in] es10x_req_decoded request to encode.
 *  \param[in] function_name ES10x function name for the log.
 *  \returns the eUICC response (caller frees), NULL on error (logged). */
struct ipa_buf *ipa_es10x_transceive(struct ipa_context *ctx, const struct asn_TYPE_descriptor_s *td,
				     const void *es10x_req_decoded, const char *function_name)
{
	struct ipa_buf *req = ipa_es10x_req_enc(td, es10x_req_decoded, function_name);

	return req ? transceive(ctx, req, function_name) : NULL;
}
