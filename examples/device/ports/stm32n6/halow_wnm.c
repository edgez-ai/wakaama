/* SPDX-License-Identifier: Apache-2.0 */
#include "halow_sleep.h"
#include "mm_halow_netif.h"
int halow_wnm_enter(void) { return mm_halow_wnm_sleep(1); }
int halow_wnm_exit(void) { return mm_halow_wnm_sleep(0); }
