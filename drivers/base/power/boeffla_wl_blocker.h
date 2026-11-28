/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Boeffla Generic Wakelock Blocker v1.1.0
 * Original Author: AndiP71 (Lord Boeffla)
 * Adapted for SMP/IRQ-safe raw_spinlock lookup on msm-4.14 (davinci)
 */
#ifndef _BOEFFLA_WL_BLOCKER_H
#define _BOEFFLA_WL_BLOCKER_H

#include <linux/types.h>

#define BOEFFLA_WL_BLOCKER_VERSION	"1.1.0"
#define LIST_WL_DEFAULT			"qcom_rx_wakelock;wlan_pno_wl;wlan_extscan_wl;ipa_WS"
#define LENGTH_LIST_WL			255
#define LENGTH_LIST_WL_DEFAULT		128
#define LENGTH_LIST_WL_SEARCH		(LENGTH_LIST_WL + LENGTH_LIST_WL_DEFAULT + 5)

bool boeffla_wl_blocker_is_blocked(const char *name);

#endif /* _BOEFFLA_WL_BLOCKER_H */
