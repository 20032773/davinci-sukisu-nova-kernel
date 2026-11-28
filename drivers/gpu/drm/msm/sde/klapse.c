// SPDX-License-Identifier: GPL-2.0
/*
 * K-Lapse v5.0 dynamic hardware RGB livedisplay & brightness-scaling engine
 * Hooks into Qualcomm SDE DSPP KCAL PCC matrix without GPU composition cost.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/sysfs.h>
#include <linux/time.h>
#include <linux/timekeeping.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/atomic.h>
#include "sde_hw_kcal_ctrl.h"
#include "klapse.h"

#define KLAPSE_VERSION	"5.0"
#define MAX_KCAL_RGB	256U
#define MIN_KCAL_RGB	1U

/* 0 = disabled, 1 = time-based livedisplay, 2 = brightness-based scaling */
static unsigned int enable_klapse;
static unsigned int daytime_r = 256, daytime_g = 256, daytime_b = 256;
static unsigned int target_r = 256, target_g = 200, target_b = 150;
static unsigned int saved_user_r = 256, saved_user_g = 256, saved_user_b = 256;
static unsigned int start_hour = 21, start_minute;
static unsigned int stop_hour = 7, stop_minute;
static unsigned int fadeback_minutes = 60;
static unsigned int klapse_scaling_rate = 30;
static unsigned int brightness_factor = 100;
static unsigned int dimmer_factor_auto;
static unsigned int bl_lower = 1, bl_upper = 1023;
static unsigned int pulse_freq = 30000;

static atomic_t current_bl_lvl = ATOMIC_INIT(512);
static u32 last_applied_r = 256, last_applied_g = 256, last_applied_b = 256;

static struct kobject *klapse_kobj;
static struct work_struct klapse_update_work;
static struct timer_list klapse_timer;

static inline u32 clamp_rgb(unsigned int v)
{
	if (v < MIN_KCAL_RGB)
		return MIN_KCAL_RGB;
	if (v > MAX_KCAL_RGB)
		return MAX_KCAL_RGB;
	return (u32)v;
}

static inline u32 apply_dimmer(u32 channel)
{
	u32 factor = READ_ONCE(brightness_factor);

	if (factor >= 100)
		return clamp_rgb(channel);
	if (factor < 10)
		factor = 10;
	return clamp_rgb((channel * factor) / 100U);
}

static void klapse_calc_time_rgb(u32 *out_r, u32 *out_g, u32 *out_b)
{
	struct timespec64 ts;
	struct tm tm_now;
	int now_mins, start_mins, stop_mins, span, elapsed, ramp;
	u32 dr = READ_ONCE(daytime_r), dg = READ_ONCE(daytime_g), db = READ_ONCE(daytime_b);
	u32 tr = READ_ONCE(target_r), tg = READ_ONCE(target_g), tb = READ_ONCE(target_b);
	bool in_night = false;

	ktime_get_real_ts64(&ts);
	time64_to_tm(ts.tv_sec - (sys_tz.tz_minuteswest * 60), 0, &tm_now);

	now_mins = tm_now.tm_hour * 60 + tm_now.tm_min;
	start_mins = (int)(READ_ONCE(start_hour) * 60 + READ_ONCE(start_minute));
	stop_mins = (int)(READ_ONCE(stop_hour) * 60 + READ_ONCE(stop_minute));

	if (start_mins == stop_mins) {
		*out_r = tr;
		*out_g = tg;
		*out_b = tb;
		return;
	}

	if (start_mins < stop_mins) {
		in_night = (now_mins >= start_mins && now_mins < stop_mins);
		span = stop_mins - start_mins;
		elapsed = now_mins - start_mins;
	} else {
		in_night = (now_mins >= start_mins || now_mins < stop_mins);
		span = (1440 - start_mins) + stop_mins;
		elapsed = (now_mins >= start_mins) ?
			  (now_mins - start_mins) :
			  ((1440 - start_mins) + now_mins);
	}

	if (!in_night) {
		*out_r = dr;
		*out_g = dg;
		*out_b = db;
		return;
	}

	ramp = (int)READ_ONCE(klapse_scaling_rate);
	if (ramp < 1)
		ramp = 1;
	if (ramp * 2 > span)
		ramp = span / 2;

	if (ramp > 0 && elapsed < ramp) {
		/* Smoothly transition daytime -> target */
		*out_r = (u32)((int)dr + (((int)tr - (int)dr) * elapsed) / ramp);
		*out_g = (u32)((int)dg + (((int)tg - (int)dg) * elapsed) / ramp);
		*out_b = (u32)((int)db + (((int)tb - (int)db) * elapsed) / ramp);
	} else if ((int)READ_ONCE(fadeback_minutes) > 0 &&
		   span - elapsed < (int)READ_ONCE(fadeback_minutes)) {
		int fb = (int)READ_ONCE(fadeback_minutes);
		int rem = span - elapsed;

		if (fb > span)
			fb = span;
		*out_r = (u32)((int)dr + (((int)tr - (int)dr) * rem) / fb);
		*out_g = (u32)((int)dg + (((int)tg - (int)dg) * rem) / fb);
		*out_b = (u32)((int)db + (((int)tb - (int)db) * rem) / fb);
	} else {
		*out_r = tr;
		*out_g = tg;
		*out_b = tb;
	}
}

static void klapse_calc_brightness_rgb(u32 bl, u32 *out_r, u32 *out_g, u32 *out_b)
{
	u32 low = READ_ONCE(bl_lower);
	u32 high = READ_ONCE(bl_upper);
	u32 dr = READ_ONCE(daytime_r), dg = READ_ONCE(daytime_g), db = READ_ONCE(daytime_b);
	u32 tr = READ_ONCE(target_r), tg = READ_ONCE(target_g), tb = READ_ONCE(target_b);
	u32 range, pos;

	if (high <= low)
		high = low + 1;

	if (bl >= high) {
		*out_r = dr;
		*out_g = dg;
		*out_b = db;
		return;
	}
	if (bl <= low) {
		*out_r = tr;
		*out_g = tg;
		*out_b = tb;
		return;
	}

	range = high - low;
	pos = bl - low;
	*out_r = (u32)((int)tr + (((int)dr - (int)tr) * (int)pos) / (int)range);
	*out_g = (u32)((int)tg + (((int)dg - (int)tg) * (int)pos) / (int)range);
	*out_b = (u32)((int)tb + (((int)db - (int)tb) * (int)pos) / (int)range);
}

static void klapse_update_work_fn(struct work_struct *work)
{
	unsigned int mode = READ_ONCE(enable_klapse);
	u32 r, g, b;

	if (mode == 0) {
		r = apply_dimmer(READ_ONCE(saved_user_r));
		g = apply_dimmer(READ_ONCE(saved_user_g));
		b = apply_dimmer(READ_ONCE(saved_user_b));
	} else if (mode == 1) {
		klapse_calc_time_rgb(&r, &g, &b);
		r = apply_dimmer(r);
		g = apply_dimmer(g);
		b = apply_dimmer(b);
	} else {
		u32 bl = (u32)atomic_read(&current_bl_lvl);

		if (bl == 0)
			return;
		klapse_calc_brightness_rgb(bl, &r, &g, &b);
		r = apply_dimmer(r);
		g = apply_dimmer(g);
		b = apply_dimmer(b);
	}

	if (r != last_applied_r || g != last_applied_g || b != last_applied_b) {
		last_applied_r = r;
		last_applied_g = g;
		last_applied_b = b;
		kcal_klapse_push_rgb(r, g, b);
	}
}

static void klapse_timer_cb(unsigned long data)
{
	if (READ_ONCE(enable_klapse) == 1) {
		schedule_work(&klapse_update_work);
		mod_timer(&klapse_timer,
			  jiffies + msecs_to_jiffies(READ_ONCE(pulse_freq)));
	}
}

void klapse_pulse_backlight(u32 bl_lvl)
{
	atomic_set(&current_bl_lvl, (int)bl_lvl);
	if (READ_ONCE(enable_klapse) == 2 && bl_lvl > 0)
		schedule_work(&klapse_update_work);
}

void klapse_notify_user_rgb(u32 r, u32 g, u32 b)
{
	WRITE_ONCE(saved_user_r, r);
	WRITE_ONCE(saved_user_g, g);
	WRITE_ONCE(saved_user_b, b);
	last_applied_r = r;
	last_applied_g = g;
	last_applied_b = b;
}

#define KLAPSE_UINT_ATTR(name, min_val, max_val)			\
static ssize_t name##_show(struct kobject *kobj,			\
			   struct kobj_attribute *attr, char *buf)	\
{									\
	return scnprintf(buf, PAGE_SIZE, "%u\n", READ_ONCE(name));	\
}									\
static ssize_t name##_store(struct kobject *kobj,			\
			    struct kobj_attribute *attr,		\
			    const char *buf, size_t count)		\
{									\
	unsigned int val;						\
	if (kstrtouint(buf, 10, &val))					\
		return -EINVAL;						\
	if (val < (min_val) || val > (max_val))				\
		return -EINVAL;						\
	WRITE_ONCE(name, val);						\
	last_applied_r = 0;						\
	schedule_work(&klapse_update_work);				\
	return count;							\
}									\
static struct kobj_attribute klapse_attr_##name =			\
	__ATTR(name, 0644, name##_show, name##_store)

static ssize_t enable_klapse_show(struct kobject *kobj,
				  struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%u\n", READ_ONCE(enable_klapse));
}

static ssize_t enable_klapse_store(struct kobject *kobj,
				   struct kobj_attribute *attr,
				   const char *buf, size_t count)
{
	unsigned int val;

	if (kstrtouint(buf, 10, &val) || val > 2)
		return -EINVAL;

	WRITE_ONCE(enable_klapse, val);
	if (val == 1)
		mod_timer(&klapse_timer,
			  jiffies + msecs_to_jiffies(READ_ONCE(pulse_freq)));
	else
		del_timer_sync(&klapse_timer);

	last_applied_r = 0;
	schedule_work(&klapse_update_work);
	return count;
}
static struct kobj_attribute klapse_attr_enable_klapse =
	__ATTR(enable_klapse, 0644, enable_klapse_show, enable_klapse_store);

static ssize_t backlight_range_show(struct kobject *kobj,
				    struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%u %u\n",
			 READ_ONCE(bl_lower), READ_ONCE(bl_upper));
}

static ssize_t backlight_range_store(struct kobject *kobj,
				     struct kobj_attribute *attr,
				     const char *buf, size_t count)
{
	unsigned int low, high;

	if (sscanf(buf, "%u %u", &low, &high) != 2)
		return -EINVAL;
	if (low >= high || high > 4095)
		return -EINVAL;

	WRITE_ONCE(bl_lower, low);
	WRITE_ONCE(bl_upper, high);
	last_applied_r = 0;
	schedule_work(&klapse_update_work);
	return count;
}
static struct kobj_attribute klapse_attr_backlight_range =
	__ATTR(backlight_range, 0644, backlight_range_show, backlight_range_store);

static ssize_t version_show(struct kobject *kobj,
			    struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", KLAPSE_VERSION);
}
static struct kobj_attribute klapse_attr_version = __ATTR_RO(version);

KLAPSE_UINT_ATTR(daytime_r, 1, 256);
KLAPSE_UINT_ATTR(daytime_g, 1, 256);
KLAPSE_UINT_ATTR(daytime_b, 1, 256);
KLAPSE_UINT_ATTR(target_r, 1, 256);
KLAPSE_UINT_ATTR(target_g, 1, 256);
KLAPSE_UINT_ATTR(target_b, 1, 256);
KLAPSE_UINT_ATTR(start_hour, 0, 23);
KLAPSE_UINT_ATTR(start_minute, 0, 59);
KLAPSE_UINT_ATTR(stop_hour, 0, 23);
KLAPSE_UINT_ATTR(stop_minute, 0, 59);
KLAPSE_UINT_ATTR(fadeback_minutes, 0, 720);
KLAPSE_UINT_ATTR(klapse_scaling_rate, 1, 360);
KLAPSE_UINT_ATTR(brightness_factor, 10, 100);
KLAPSE_UINT_ATTR(dimmer_factor_auto, 0, 1);
KLAPSE_UINT_ATTR(pulse_freq, 1000, 600000);

static struct attribute *klapse_attrs[] = {
	&klapse_attr_enable_klapse.attr,
	&klapse_attr_daytime_r.attr,
	&klapse_attr_daytime_g.attr,
	&klapse_attr_daytime_b.attr,
	&klapse_attr_target_r.attr,
	&klapse_attr_target_g.attr,
	&klapse_attr_target_b.attr,
	&klapse_attr_start_hour.attr,
	&klapse_attr_start_minute.attr,
	&klapse_attr_stop_hour.attr,
	&klapse_attr_stop_minute.attr,
	&klapse_attr_fadeback_minutes.attr,
	&klapse_attr_klapse_scaling_rate.attr,
	&klapse_attr_brightness_factor.attr,
	&klapse_attr_dimmer_factor_auto.attr,
	&klapse_attr_backlight_range.attr,
	&klapse_attr_pulse_freq.attr,
	&klapse_attr_version.attr,
	NULL
};

static const struct attribute_group klapse_attr_group = {
	.attrs = klapse_attrs,
};

static int __init klapse_init(void)
{
	int ret;

	INIT_WORK(&klapse_update_work, klapse_update_work_fn);
	setup_timer(&klapse_timer, klapse_timer_cb, 0);

	klapse_kobj = kobject_create_and_add("klapse", NULL);
	if (!klapse_kobj)
		return -ENOMEM;

	ret = sysfs_create_group(klapse_kobj, &klapse_attr_group);
	if (ret) {
		kobject_put(klapse_kobj);
		klapse_kobj = NULL;
		return ret;
	}

	return 0;
}
late_initcall(klapse_init);
