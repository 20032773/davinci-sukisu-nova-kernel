/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Qualcomm Bolero Sound Control v3.6 for sm6150 (davinci)
 * Exposes /sys/kernel/sound_control/ compatible with FKM, EXKM, and SmartPack.
 */
#ifndef _BOLERO_SOUND_CONTROL_H_
#define _BOLERO_SOUND_CONTROL_H_

#include <linux/types.h>
#include "bolero-cdc.h"
#include "internal.h"

void bolero_sc_init(struct bolero_priv *priv);
u8 bolero_sc_filter_write(struct bolero_priv *priv, u16 full_reg, u8 raw_val);

#endif /* _BOLERO_SOUND_CONTROL_H_ */
