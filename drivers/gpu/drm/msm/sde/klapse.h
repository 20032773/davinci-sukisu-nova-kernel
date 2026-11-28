/* SPDX-License-Identifier: GPL-2.0 */
/*
 * K-Lapse v5.0 dynamic RGB / livedisplay engine for Qualcomm SDE KCAL
 * Original concept: tanish2k09
 * Clean non-blocking workqueue implementation for sm6150 / davinci
 */
#ifndef _SDE_KLAPSE_H_
#define _SDE_KLAPSE_H_

#include <linux/types.h>

#ifdef CONFIG_KLAPSE
void klapse_pulse_backlight(u32 bl_lvl);
void klapse_notify_user_rgb(u32 r, u32 g, u32 b);
#else
static inline void klapse_pulse_backlight(u32 bl_lvl) {}
static inline void klapse_notify_user_rgb(u32 r, u32 g, u32 b) {}
#endif

void kcal_klapse_push_rgb(u32 r, u32 g, u32 b);

#endif /* _SDE_KLAPSE_H_ */
