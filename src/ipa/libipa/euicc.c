/*
 * Copyrighct (c) 2025 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * Author: Philipp Maier <pmaier@sysmocom.de> / sysmocom - s.f.m.c. GmbH
 */

#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <errno.h>
#include <onomondo/ipa/mem.h>
#include <onomondo/ipa/utils.h>
#include <onomondo/ipa/scard.h>
#include <onomondo/ipa/log.h>
#include <onomondo/ipa/ipad.h>
#include "context.h"
#include "euicc.h"
#include "utils.h"

#define STORE_DATA_CLA 0x80
#define STORE_DATA_INS 0xE2
#define STORE_DATA_P1_LAST_BLOCK 0x91
#define STORE_DATA_P1_MORE_BLOCKS 0x11

#define GET_RESPONSE_CLA 0x00
#define GET_RESPONSE_INS 0xC0

#define SELECT_CLA 0x00
#define SELECT_INS 0xA4

#define MANAGE_CHANNEL_CLA 0x00
#define MANAGE_CHANNEL_INS 0x70

#define MAX_BLOCKSIZE_TX 255
#define MAX_BLOCKSIZE_RX 256

/* 9000, or 91XX with a proactive command pending, both indicate success (SGP.22, section 5.7.2; ETSI TS 102 221,
 * section 10.2.1.1). */
static bool sw_ok(uint16_t sw)
{
	return sw == 0x9000 || (sw & 0xff00) == 0x9100;
}

struct req_apdu {
	uint8_t cla;
	uint8_t ins;
	uint8_t p1;
	uint8_t p2;
	uint8_t lc;
	uint16_t le;
	const uint8_t *data;
};

struct res_apdu {
	uint16_t le;
	const uint8_t *data;
	uint16_t sw;
};

/* Wire bytes of one APDU exchange, on the stack: the request is formatted into req, the response lands in res. */
struct apdu_io {
	struct ipa_buf req;
	struct ipa_buf res;
	uint8_t tx[6 + 255];
	uint8_t rx[MAX_BLOCKSIZE_RX + 2];
};

static void apdu_io_init(struct apdu_io *io)
{
	io->req.data = io->tx;
	io->req.data_len = sizeof(io->tx);
	io->req.len = 0;
	io->res.data = io->rx;
	io->res.data_len = sizeof(io->rx);
	io->res.len = 0;
}

/* Format the given req_apdu struct into the request buffer of io, which then contains the APDU
 * bytes to send. */
static void format_req_apdu(struct apdu_io *io, const struct req_apdu *req_apdu)
{
	struct ipa_buf *buf_req = &io->req;

	buf_req->data[0] = req_apdu->cla;
	buf_req->data[1] = req_apdu->ins;
	buf_req->data[2] = req_apdu->p1;
	buf_req->data[3] = req_apdu->p2;

	if (req_apdu->lc > 0 && req_apdu->le == 0) {
		/* Send data (no response data expected) */
		buf_req->data[4] = req_apdu->lc;
		memcpy(buf_req->data + 5, req_apdu->data, req_apdu->lc);
		buf_req->len = 5 + req_apdu->lc;
	} else if (req_apdu->lc == 0 && req_apdu->le > 0) {
		/* Receive data (no data to send) */
		if (req_apdu->le < 256)
			buf_req->data[4] = req_apdu->le;
		else
			/* See also ETSI TS 102 221, section 10.1.6 */
			buf_req->data[4] = 0;
		buf_req->len = 5;
	} else if (req_apdu->lc == 0 && req_apdu->le == 0) {
		/* No data to send and no receive data expected */
		buf_req->data[4] = 0;
		buf_req->len = 5;
	} else {
		/* Case 4: send data and expect response data. A T=0 TPDU reader cannot send this, so the caller
		 * sets le only for a transport that takes APDUs (a modem). */
		buf_req->data[4] = req_apdu->lc;
		memcpy(buf_req->data + 5, req_apdu->data, req_apdu->lc);
		buf_req->data[5 + req_apdu->lc] = req_apdu->le < 256 ? req_apdu->le : 0;
		buf_req->len = 6 + req_apdu->lc;
	}
}

/* Take the received APDU bytes in res_encoded and parse them into an APDU
 * struct (res_apdu) */
static int parse_res_apdu(struct res_apdu *res_apdu, const struct ipa_buf *res_encoded)
{
	memset(res_apdu, 0, sizeof(*res_apdu));

	/* The encoded response should at least contain 2 byte status word */
	if (res_encoded->len < 2)
		return -EINVAL;

	res_apdu->le = res_encoded->len - 2;
	res_apdu->data = res_encoded->data;

	res_apdu->sw = res_encoded->data[res_apdu->le] << 8;
	res_apdu->sw |= res_encoded->data[res_apdu->le + 1];

	return 0;
}

/* Size of the ES10x response buffer for a first response block: the BER-TLV header names the length of the whole
 * message. A header that is unusable or names more than IPA_LEN_EUICC_BUF_MAX is not trusted for the allocation,
 * the buffer then starts small and grows with the blocks that actually arrive. */
static size_t es10x_res_size(const struct res_apdu *first)
{
	size_t val_len, hdr_len = ipa_tlv_tl(first->data, first->le, NULL, &val_len);

	if (!hdr_len || val_len > IPA_LEN_EUICC_BUF_MAX - hdr_len)
		return IPA_LEN_EUICC_BUF;
	return hdr_len + val_len > first->le ? hdr_len + val_len : first->le;
}

/* Append the data of a response APDU to the ES10x response, growing the buffer when needed. The buffer is
 * allocated here, with the first response block that carries data. */
static struct ipa_buf *append_es10x_res(struct ipa_buf *es10x_res_ptr, const struct res_apdu *res_apdu)
{
	size_t realloc_size;

	if (!res_apdu->le)
		return es10x_res_ptr;
	if (!es10x_res_ptr)
		es10x_res_ptr = ipa_buf_alloc(es10x_res_size(res_apdu));
	if (es10x_res_ptr->len + res_apdu->le > es10x_res_ptr->data_len) {
		realloc_size = ((es10x_res_ptr->len + res_apdu->le) / IPA_LEN_EUICC_BUF + 1) * IPA_LEN_EUICC_BUF;

		IPA_LOGP(
			SEUICC, LDEBUG,
			"eUICC response buffer exhausted, reallocating more memory (have: %zu bytes, required: %zu bytes, will allocate: %zu bytes)\n",
			es10x_res_ptr->data_len, es10x_res_ptr->len + res_apdu->le, realloc_size);

		/* Reallocate the buffer with enough space for one additional block of size MAX_BLOCKSIZE_RX */
		es10x_res_ptr = ipa_buf_realloc(es10x_res_ptr, realloc_size);
		assert(es10x_res_ptr);
	}

	memcpy(es10x_res_ptr->data + es10x_res_ptr->len, res_apdu->data, res_apdu->le);
	es10x_res_ptr->len += res_apdu->le;
	return es10x_res_ptr;
}

static int send_es10x_block(struct ipa_context *ctx, uint16_t *sw, struct ipa_buf **es10x_res,
			    const struct ipa_buf *es10x_req, size_t offset, uint8_t block_nr)
{
	size_t len_req;
	int rc;
	struct req_apdu req_apdu = { 0 };
	struct res_apdu res_apdu = { 0 };
	struct apdu_io io;
	uint8_t channel = ctx->channel;

	apdu_io_init(&io);

	len_req = es10x_req->len - offset;

	/* fill in request APDU for STORE DATA
	 * (see also GSMA SGP.22, section 5.7.2) */
	req_apdu.cla = STORE_DATA_CLA | channel;
	req_apdu.ins = STORE_DATA_INS;
	if (len_req > MAX_BLOCKSIZE_TX)
		req_apdu.p1 = STORE_DATA_P1_MORE_BLOCKS;
	else
		req_apdu.p1 = STORE_DATA_P1_LAST_BLOCK;
	req_apdu.p2 = block_nr;
	if (len_req > MAX_BLOCKSIZE_TX)
		req_apdu.lc = MAX_BLOCKSIZE_TX;
	else
		req_apdu.lc = (uint8_t)len_req;
	req_apdu.data = es10x_req->data + offset;
	/* Le '00' (SGP.22, section 5.7.2, Table 47): the terminal fetches the response of the last block. */
	if (req_apdu.p1 == STORE_DATA_P1_LAST_BLOCK && ctx->cfg->es10x_case4)
		req_apdu.le = 256;

	/* transceive block */
	format_req_apdu(&io, &req_apdu);
	rc = ipa_scard_transceive(ctx->scard_ctx, &io.res, &io.req);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "unable to send ES10x block %u, offset=%zu\n", block_nr, offset);
		ctx->check_scard = true;
		return rc;
	}

	/* parse response */
	rc = parse_res_apdu(&res_apdu, &io.res);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "invalid response while sending ES10x block %u, offset=%zu\n", block_nr,
			 offset);
		return rc;
	}
	*sw = res_apdu.sw;
	/* The response data of a Case 4 command comes with the answer to STORE DATA. */
	if (req_apdu.le && res_apdu.le)
		*es10x_res = append_es10x_res(*es10x_res, &res_apdu);

	IPA_LOGP(SEUICC, LINFO, "successfully sent ES10x block %u, offset=%zu, sw=%04x\n", block_nr, offset, *sw);

	/* Return how many data we have sent. */
	return req_apdu.lc;
}

static int recv_es10x_block(struct ipa_context *ctx, uint16_t *sw, struct ipa_buf **es10x_res, uint16_t block_len,
			    uint8_t block_nr)
{
	int rc;
	struct req_apdu req_apdu = { 0 };
	struct res_apdu res_apdu = { 0 };
	struct apdu_io io;
	uint8_t channel = ctx->channel;
	size_t res_len = *es10x_res ? (*es10x_res)->len : 0;

	/* We only support channel 0-3 */
	assert(channel <= 3);

	apdu_io_init(&io);

	/* In case the expected block length exceeds our buffer limit, we must
	 * clip. This is no problem since it is always up to the caller to
	 * check by the return code how many bytes were actually transmitted.
	 * The caller also must evaluate the status word to know if there are
	 * still bytes available in the GET RESPONSE buffer of the eUICC. */
	if (block_len > MAX_BLOCKSIZE_RX)
		block_len = MAX_BLOCKSIZE_RX;

	/* fill in request APDU for GET RESPONSE
	 * (see also ISO/IEC 7816-4, 7.6.1) */
	req_apdu.cla = GET_RESPONSE_CLA | channel;
	req_apdu.ins = GET_RESPONSE_INS;
	req_apdu.p1 = 0x00;
	req_apdu.p2 = 0x00;
	req_apdu.lc = 0;
	req_apdu.le = block_len;

	/* receive block */
	format_req_apdu(&io, &req_apdu);
	rc = ipa_scard_transceive(ctx->scard_ctx, &io.res, &io.req);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "unable to receive ES10x block %u, offset=%zu\n", block_nr, res_len);
		ctx->check_scard = true;
		return -EIO;
	}

	/* parse response */
	rc = parse_res_apdu(&res_apdu, &io.res);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "invalid response while receiving ES10x block %u, offset=%zu\n", block_nr,
			 res_len);
		return -EINVAL;
	}
	/* A block shorter than announced is an error, except for no data at all: the caller decides on the
	 * status word whether to ask again. */
	if (res_apdu.le != block_len && res_apdu.le != 0) {
		IPA_LOGP(
			SEUICC, LERROR,
			"unexpected block length (expected:%u, got:%u, sw=%04x) while receiving ES10x block %u, offset=%zu\n",
			block_len, res_apdu.le, res_apdu.sw, block_nr, res_len);
		return -EINVAL;
	}
	*es10x_res = append_es10x_res(*es10x_res, &res_apdu);
	*sw = res_apdu.sw;

	if (res_apdu.le)
		IPA_LOGP(SEUICC, LINFO, "successfully received ES10x block %u, offset=%zu, sw=%04x\n", block_nr,
			 (*es10x_res)->len, *sw);

	/* Return how many data we have received. */
	return res_apdu.le;
}

static int euicc_transceive_es10x(struct ipa_context *ctx, struct ipa_buf **es10x_res, const struct ipa_buf *es10x_req)
{
	uint16_t sw;
	uint16_t block_len = 0;
	uint8_t block_nr = 0;
	size_t offset = 0;
	bool retried = false;
	int rc;

	while (1) {
		rc = send_es10x_block(ctx, &sw, es10x_res, es10x_req, offset, block_nr);
		if (rc < 0)
			return -EIO;
		offset += rc;
		block_nr++;

		/* Check if we are done */
		if (offset >= es10x_req->len)
			break;

		/* The eUICC should ACK each block with SW=9000 (or 91XX), the last block
		 * be confirmed with 61xx to indicate that response data is
		 * available */
		if (!sw_ok(sw) && offset < es10x_req->len) {
			IPA_LOGP(SEUICC, LERROR, "ES10x transmission aborted early by eUICC, sw=%04x\n", sw);
			break;
		}

		/* We can only transmit a maximum amount of 255 blocks in one
		 * STORE DATA cycle. */
		if (block_nr == 255) {
			IPA_LOGP(SEUICC, LERROR, "ES10x request exceeds maximum transmission length (%zu)!\n",
				 es10x_req->len);
			return -EINVAL;
		}
	}

	/* When the transfer of the ES10x request is done, we expect the eUICC
	 * to answer with a response. */
	if (sw_ok(sw)) {
		IPA_LOGP(SEUICC, LINFO, "ES10x transmission successful, sw=%04x\n", sw);
		return 0;
	} else if ((sw & 0xff00) == 0x6100) {
		block_nr = 0;

		while (1) {
			/* As many blocks as a request may have: the eUICC could announce more data for ever */
			if (block_nr == 255) {
				IPA_LOGP(SEUICC, LERROR, "ES10x response exceeds maximum length (%zu)!\n",
					 (*es10x_res)->len);
				return -EINVAL;
			}

			/* See also ISO/IEC 7816-4, section 7.4.2 and ETSI TS 102 221, section 10.1.6 */
			if ((sw & 0xff) == 0)
				block_len = 256;
			else
				block_len = sw & 0xff;

			rc = recv_es10x_block(ctx, &sw, es10x_res, block_len, block_nr);
			if (rc < 0)
				return -EIO;
			if (rc == 0) {
				/* The eUICC announced data with 61xx, yet GET RESPONSE came back with the status word
				 * alone (seen through a modem). A 61xx answer asks for another GET RESPONSE
				 * (ISO/IEC 7816-4, section 7.6.1), so ask once more before giving up. */
				if (retried || (sw & 0xff00) != 0x6100) {
					IPA_LOGP(SEUICC, LERROR,
						 "no data in GET RESPONSE for ES10x block %u, sw=%04x\n", block_nr, sw);
					/* the function ran, its response is lost */
					return -ENODATA;
				}
				IPA_LOGP(SEUICC, LINFO,
					 "no data in GET RESPONSE for ES10x block %u, sw=%04x, retrying once\n",
					 block_nr, sw);
				retried = true;
				continue;
			}
			block_nr++;

			if (sw_ok(sw)) {
				IPA_LOGP(SEUICC, LINFO, "ES10x transmission successful, sw=%04x\n", sw);
				return 0;
			}

			if ((sw & 0xff00) != 0x6100) {
				IPA_LOGP(SEUICC, LINFO, "ES10x transmission failed, sw=%04x\n", sw);
				return -EINVAL;
			}
		}
	} else {
		IPA_LOGP(SEUICC, LERROR, "ES10x transmission failed! sw=%04x\n", sw);
		return -EINVAL;
	}

	return 0;
}

/* ES10x functions that only read (GetEUICCInfo1/2, ListNotification, RetrieveNotificationsList,
 * ProfileInfoList, GetEUICCChallenge, EuiccConfiguredAddresses, GetEuiccData, GetRAT,
 * GetEimConfigurationData, GetCerts): sending one again changes nothing on the eUICC. */
static bool es10x_read_only(const struct ipa_buf *es10x_req)
{
	static const uint8_t tags[] = { 0x20, 0x22, 0x28, 0x2B, 0x2D, 0x2E, 0x3C, 0x3E, 0x43, 0x55, 0x56 };
	size_t i;

	if (es10x_req->len < 2 || es10x_req->data[0] != 0xBF)
		return false;
	for (i = 0; i < sizeof(tags); i++) {
		if (es10x_req->data[1] == tags[i])
			return true;
	}
	return false;
}

/*! Transceive eUICC/es10x APDU.
 *  \param[inout] ctx pointer to ipa_context.
 *  \param[in] es10x_req buffer with eUICC/es10x request.
 *  \returns IPA_BUF with ES10x response on success, NULL on failure. */
struct ipa_buf *ipa_euicc_transceive_es10x(struct ipa_context *ctx, const struct ipa_buf *es10x_req)
{
	struct ipa_buf *es10x_res = NULL;
	int rc;

	IPA_LOGP(SEUICC, LDEBUG, "sending %zu bytes to eUICC (buffer size: %zu bytes)\n", es10x_req->len,
		 es10x_req->data_len);

	rc = euicc_transceive_es10x(ctx, &es10x_res, es10x_req);
	if (rc == -ENODATA && es10x_read_only(es10x_req)) {
		/* The eUICC loses a pending response when something else uses the card between two GET
		 * RESPONSE commands (the modem during an attach, an on-card IPAe during a BIP session) and
		 * answers 6F00 or 6D00. A function that only reads is simply asked again, once. */
		IPA_LOGP(SEUICC, LINFO, "response of a read-only ES10x function lost, sending it again\n");
		if (es10x_res)
			IPA_FREE(es10x_res);
		es10x_res = NULL;
		rc = euicc_transceive_es10x(ctx, &es10x_res, es10x_req);
	}

	if (rc < 0) {
		if (rc == -ENODATA)
			ctx->check_scard = true;
		if (es10x_res)
			IPA_FREE(es10x_res);
		return NULL;
	}

	/* Success without response data (e.g. a LoadBoundProfilePackage segment): an empty buffer. */
	if (!es10x_res)
		es10x_res = ipa_buf_alloc(0);

	IPA_LOGP(SEUICC, LDEBUG, "received %zu bytes from eUICC (buffer size: %zu bytes)\n", es10x_res->len,
		 es10x_res->data_len);

	return es10x_res;
}

/* Send TERMINAL CAPABILITY (ETSI TS 102 221, section 11.1.19): template tag A9, tag 84 = eUICC-related IoT
 * Device capabilities with b1 = IPAd supported (SGP.32, section 3.8.2). */
static int send_termcap(struct ipa_context *ctx)
{
	const uint8_t termcap[] = { 0xA9, 0x03, 0x84, 0x01, 0x01 };
	int rc;
	struct req_apdu req_apdu = { 0 };
	struct res_apdu res_apdu = { 0 };
	struct apdu_io io;

	apdu_io_init(&io);

	/* send TERMINAL CAPABILITY */
	req_apdu.cla = 0x80;
	req_apdu.ins = 0xAA;
	req_apdu.p1 = 0x00;
	req_apdu.p2 = 0x00;
	req_apdu.lc = sizeof(termcap);
	req_apdu.data = termcap;
	format_req_apdu(&io, &req_apdu);

	/* Best effort throughout: SGP.32 mandates the command but leaves a rejection unspecified, some eUICCs
	 * answer 6D00 (INS not supported) and some transports refuse to carry it at all (a modem's
	 * AT+CSIM), while ES10 works regardless. MANAGE CHANNEL right after this is the real link check. */
	rc = ipa_scard_transceive(ctx->scard_ctx, &io.res, &io.req);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LINFO, "TERMINAL CAPABILITY not delivered (transport error), continuing\n");
		goto exit;
	}

	rc = parse_res_apdu(&res_apdu, &io.res);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LINFO, "invalid response to TERMINAL CAPABILITY, continuing\n");
		goto exit;
	}

	if (!sw_ok(res_apdu.sw)) {
		IPA_LOGP(SEUICC, LINFO, "eUICC rejected TERMINAL CAPABILITY, sw=%04x, continuing\n", res_apdu.sw);
		goto exit;
	}

	IPA_LOGP(SEUICC, LINFO, "TERMINAL CAPABILITY sent\n");
exit:
	return 0;
}

static int select_isd_r(struct ipa_context *ctx)
{
	const uint8_t aid_isd_r[] = { 0xA0, 0x00, 0x00, 0x05, 0x59, 0x10, 0x10, 0xFF,
				      0xFF, 0xFF, 0xFF, 0x89, 0x00, 0x00, 0x01, 0x00 };

	int rc;
	struct req_apdu req_apdu = { 0 };
	struct res_apdu res_apdu = { 0 };
	struct apdu_io io;
	uint8_t channel = ctx->channel;

	/* We only support channel 0-3 */
	assert(channel <= 3);

	apdu_io_init(&io);

	/* SELECT ADF.ISD-R */
	req_apdu.cla = SELECT_CLA | channel;
	req_apdu.ins = SELECT_INS;
	req_apdu.p1 = 0x04;
	req_apdu.p2 = 0x04;
	req_apdu.lc = 16;
	req_apdu.le = 0;
	req_apdu.data = aid_isd_r;
	format_req_apdu(&io, &req_apdu);

	rc = ipa_scard_transceive(ctx->scard_ctx, &io.res, &io.req);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "unable select ISD-R due to communication error\n");
		ctx->check_scard = true;
		rc = -EIO;
		goto exit;
	}

	rc = parse_res_apdu(&res_apdu, &io.res);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "invalid response while selecting ISD-R\n");
		rc = -EINVAL;
		goto exit;
	}

	/* 9000 comes from a reader that has fetched the response itself */
	if ((res_apdu.sw & 0xFF00) != 0x6100 && !sw_ok(res_apdu.sw)) {
		IPA_LOGP(SEUICC, LERROR, "failed to select ISD-R, sw=%04x\n", res_apdu.sw);
		rc = -EINVAL;
		goto exit;
	}

	IPA_LOGP(SEUICC, LINFO, "ISD-R selected\n");
exit:
	return rc;
}

static int manage_channel(struct ipa_context *ctx, bool close)
{
	int rc;
	struct req_apdu req_apdu = { 0 };
	struct res_apdu res_apdu = { 0 };
	struct apdu_io io;
	const char *verb = close ? "close" : "open";

	if (ctx->cfg->euicc_channel == 0) {
		IPA_LOGP(SEUICC, LINFO, "using the basic logical channel, no need to %s a channel\n", verb);
		ctx->channel = 0;
		return 0;
	}

	if (close && ctx->channel == 0)
		return 0;

	apdu_io_init(&io);

	/* MANAGE CHANNEL (GlobalPlatform Card Specification, section 11.7): open lets the eUICC assign the channel
	 * and returns its number in one byte, close names the channel in P2. */
	req_apdu.cla = MANAGE_CHANNEL_CLA;
	req_apdu.ins = MANAGE_CHANNEL_INS;
	if (close) {
		req_apdu.p1 = 0x80;
		req_apdu.p2 = ctx->channel;
		req_apdu.le = 0;
	} else {
		req_apdu.p1 = 0x00;
		req_apdu.p2 = 0x00;
		req_apdu.le = 1;
	}
	req_apdu.lc = 0;
	format_req_apdu(&io, &req_apdu);

	rc = ipa_scard_transceive(ctx->scard_ctx, &io.res, &io.req);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "unable to %s logical channel due to communication error with eUICC\n", verb);
		ctx->check_scard = true;
		rc = -EIO;
		goto exit;
	}

	rc = parse_res_apdu(&res_apdu, &io.res);
	if (rc < 0) {
		IPA_LOGP(SEUICC, LERROR, "invalid response from eUICC, cannot %s logical channel\n", verb);
		rc = -EINVAL;
		goto exit;
	}

	if (!sw_ok(res_apdu.sw)) {
		IPA_LOGP(SEUICC, LERROR, "failed to %s logical channel, sw=%04x\n", verb, res_apdu.sw);
		rc = -EINVAL;
		goto exit;
	}

	if (close) {
		IPA_LOGP(SEUICC, LINFO, "logical channel %u closed\n", ctx->channel);
		ctx->channel = 0;
		goto exit;
	}

	/* The short CLA encoding used here carries channels 0-3 (ISO/IEC 7816-4, section 5.1.1) */
	if (res_apdu.le != 1 || res_apdu.data[0] == 0 || res_apdu.data[0] > 3) {
		IPA_LOGP(SEUICC, LERROR, "eUICC assigned an unusable logical channel (%u response bytes, channel %u)\n",
			 res_apdu.le, res_apdu.data[0]);
		rc = -EINVAL;
		goto exit;
	}
	ctx->channel = res_apdu.data[0];
	IPA_LOGP(SEUICC, LINFO, "logical channel %u opened\n", ctx->channel);
exit:
	return rc;
}

/*! open the communication channel between eUICC and IPAd.
 *  \param[inout] ctx pointer to ipa_context.
 *  \returns 0 on success, negative on error. */
int ipa_euicc_init_es10x(struct ipa_context *ctx)
{
	int rc;

	rc = send_termcap(ctx);
	if (rc < 0)
		return rc;

	rc = manage_channel(ctx, false);
	if (rc < 0)
		return rc;

	rc = select_isd_r(ctx);
	return rc;
}

/*! close the communication channel between eUICC and IPAd.
 *  \param[inout] ctx pointer to ipa_context.
 *  \returns 0 on success, negative on error. */
int ipa_euicc_close_es10x(struct ipa_context *ctx)
{
	return manage_channel(ctx, true);
}
