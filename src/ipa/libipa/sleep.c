/*
 * Copyright (c) 2026 Onomondo ApS. All rights reserved.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <unistd.h>
#include <onomondo/ipa/http.h>

/* Default of ipa_sleep(), in a file of its own: a platform that defines ipa_sleep() needs no sleep(). */
__attribute__((weak)) void ipa_sleep(unsigned int seconds)
{
	sleep(seconds);
}
