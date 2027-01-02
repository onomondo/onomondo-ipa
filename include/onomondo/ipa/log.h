/*
 * Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#pragma once

#include <stdio.h>
#include <stdint.h>

/* Calls above this level (-1: all) are compiled out with their strings. */
#ifndef IPA_LOG_MAX_LEVEL
#define IPA_LOG_MAX_LEVEL LDEBUG
#endif

/* Nonzero: compiled-in calls print only their source file and line, which drops the format strings. */
#ifndef IPA_LOG_TERSE
#define IPA_LOG_TERSE 0
#endif

#ifdef __FILE_NAME__
#define IPA_LOG_FILE __FILE_NAME__
#else /* gcc before version 12 */
#define IPA_LOG_FILE __FILE__
#endif

/* True when calls at this level are compiled in, to guard work that only feeds the log. */
#define IPA_LOG_ENABLED(level) ((int)(level) <= IPA_LOG_MAX_LEVEL)

/*! macro to print a log line.
 *  \param[in] subsys log subsystem identifier.
 *  \param[in] level log level identifier.
 *  \param[in] fmt formtstring.
 *  \param[in] args formatstring arguments. */
#define IPA_LOGP(subsys, level, fmt, args...)                                                                     \
	do {                                                                                                      \
		if (!IPA_LOG_ENABLED(level))                                                                      \
			;                                                                                         \
		else if (IPA_LOG_TERSE)                                                                           \
			ipa_logp((uint32_t)(subsys) << 2 | (uint32_t)(level), "%s:%d\n", IPA_LOG_FILE, __LINE__); \
		else                                                                                              \
			ipa_logp((uint32_t)(subsys) << 2 | (uint32_t)(level), fmt, ##args);                       \
	} while (0)

#ifdef __cplusplus
extern "C" {
#endif
void ipa_logp(uint32_t subsys_level, const char *format, ...) __attribute__((format(printf, 2, 3)));
#ifdef __cplusplus
}
#endif

enum log_subsys {
	SMAIN,
	SHTTP,
	SSCARD,
	SIPA,
	SES10X,
	SES10B,
	SEUICC,
	SESIPA,
	_NUM_LOG_SUBSYS
};

enum log_level {
	LERROR,
	LINFO,
	LDEBUG,
	_NUM_LOG_LEVEL
};
