// SPDX-License-Identifier: GPL-2.0
/*
 * Qualcomm Bolero Sound Control v3.6 for sm6150 (davinci)
 * Controls hardware RX/TX/WSA digital volume registers via /sys/kernel/sound_control/
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/mutex.h>
#include <linux/sysfs.h>
#include "bolero-cdc-registers.h"
#include "bolero_sound_control.h"

#define SOUND_CONTROL_VERSION	"sound control 3.6"
#define SC_MIN_GAIN		(-40)
#define SC_MAX_GAIN		20
#define HW_VOL_MIN		(-84)
#define HW_VOL_MAX		40

static struct bolero_priv *sc_bolero_priv;
static struct kobject *sound_control_kobj;

static int headphone_gain_l;
static int headphone_gain_r;
static int earpiece_gain;
static int speaker_gain_l;
static int speaker_gain_r;
static int mic_gain;
static int cameramic_gain;

/* Cached raw ALSA s8 values before sound_control offset */
static s8 raw_rx0_vol;
static s8 raw_rx1_vol;
static s8 raw_rx2_vol;
static s8 raw_wsa_rx0_vol;
static s8 raw_wsa_rx1_vol;
static s8 raw_tx0_vol;
static s8 raw_tx1_vol;
static s8 raw_tx2_vol;
static s8 raw_tx3_vol;

static inline u8 clamp_bolero_vol(s8 base, int offset)
{
	int target = (int)base + offset;

	if (target < HW_VOL_MIN)
		target = HW_VOL_MIN;
	else if (target > HW_VOL_MAX)
		target = HW_VOL_MAX;

	return (u8)(s8)target;
}

u8 bolero_sc_filter_write(struct bolero_priv *priv, u16 full_reg, u8 raw_val)
{
	s8 s_raw = (s8)raw_val;

	if (!sc_bolero_priv && priv)
		sc_bolero_priv = priv;

	switch (full_reg) {
	case BOLERO_CDC_RX_RX0_RX_VOL_CTL:
		raw_rx0_vol = s_raw;
		return clamp_bolero_vol(s_raw,
			READ_ONCE(headphone_gain_l) + READ_ONCE(earpiece_gain));
	case BOLERO_CDC_RX_RX1_RX_VOL_CTL:
		raw_rx1_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(headphone_gain_r));
	case BOLERO_CDC_RX_RX2_RX_VOL_CTL:
		raw_rx2_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(speaker_gain_l));
	case BOLERO_CDC_WSA_RX0_RX_VOL_CTL:
		raw_wsa_rx0_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(speaker_gain_l));
	case BOLERO_CDC_WSA_RX1_RX_VOL_CTL:
		raw_wsa_rx1_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(speaker_gain_r));
	case BOLERO_CDC_TX0_TX_VOL_CTL:
		raw_tx0_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(mic_gain));
	case BOLERO_CDC_TX1_TX_VOL_CTL:
		raw_tx1_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(mic_gain));
	case BOLERO_CDC_TX2_TX_VOL_CTL:
		raw_tx2_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(cameramic_gain));
	case BOLERO_CDC_TX3_TX_VOL_CTL:
		raw_tx3_vol = s_raw;
		return clamp_bolero_vol(s_raw, READ_ONCE(cameramic_gain));
	default:
		return raw_val;
	}
}

static void bolero_sc_push_reg(u16 full_reg, s8 base_val, int offset)
{
	struct bolero_priv *priv = READ_ONCE(sc_bolero_priv);
	int macro_id;
	u16 local_reg;
	u8 val;

	if (!priv || !priv->write_dev)
		return;

	macro_id = bolero_get_macro_id(priv->va_without_decimation, full_reg);
	if (macro_id < 0 || !priv->macros_supported[macro_id])
		return;

	val = clamp_bolero_vol(base_val, offset);
	mutex_lock(&priv->io_lock);
	local_reg = full_reg - macro_id_base_offset[macro_id];
	priv->write_dev(priv, (u16)macro_id, local_reg, val);
	mutex_unlock(&priv->io_lock);
}

static int parse_clamped_pair(const char *buf, int *out_l, int *out_r)
{
	int l = 0, r = 0, cnt;

	cnt = sscanf(buf, "%d %d", &l, &r);
	if (cnt == 1)
		r = l;
	else if (cnt != 2)
		return -EINVAL;

	if (l < SC_MIN_GAIN)
		l = SC_MIN_GAIN;
	else if (l > SC_MAX_GAIN)
		l = SC_MAX_GAIN;

	if (r < SC_MIN_GAIN)
		r = SC_MIN_GAIN;
	else if (r > SC_MAX_GAIN)
		r = SC_MAX_GAIN;

	*out_l = l;
	*out_r = r;
	return 0;
}

static ssize_t headphone_gain_show(struct kobject *kobj,
				   struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d %d\n",
			 READ_ONCE(headphone_gain_l),
			 READ_ONCE(headphone_gain_r));
}

static ssize_t headphone_gain_store(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int l = 0, r = 0;

	if (parse_clamped_pair(buf, &l, &r))
		return -EINVAL;

	WRITE_ONCE(headphone_gain_l, l);
	WRITE_ONCE(headphone_gain_r, r);
	bolero_sc_push_reg(BOLERO_CDC_RX_RX0_RX_VOL_CTL,
			   raw_rx0_vol, l + READ_ONCE(earpiece_gain));
	bolero_sc_push_reg(BOLERO_CDC_RX_RX1_RX_VOL_CTL, raw_rx1_vol, r);
	return count;
}

static ssize_t speaker_gain_show(struct kobject *kobj,
				 struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d %d\n",
			 READ_ONCE(speaker_gain_l),
			 READ_ONCE(speaker_gain_r));
}

static ssize_t speaker_gain_store(struct kobject *kobj,
				  struct kobj_attribute *attr,
				  const char *buf, size_t count)
{
	int l = 0, r = 0;

	if (parse_clamped_pair(buf, &l, &r))
		return -EINVAL;

	WRITE_ONCE(speaker_gain_l, l);
	WRITE_ONCE(speaker_gain_r, r);
	bolero_sc_push_reg(BOLERO_CDC_RX_RX2_RX_VOL_CTL, raw_rx2_vol, l);
	bolero_sc_push_reg(BOLERO_CDC_WSA_RX0_RX_VOL_CTL, raw_wsa_rx0_vol, l);
	bolero_sc_push_reg(BOLERO_CDC_WSA_RX1_RX_VOL_CTL, raw_wsa_rx1_vol, r);
	return count;
}

static ssize_t earpiece_gain_show(struct kobject *kobj,
				  struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", READ_ONCE(earpiece_gain));
}

static ssize_t earpiece_gain_store(struct kobject *kobj,
				   struct kobj_attribute *attr,
				   const char *buf, size_t count)
{
	int val;

	if (kstrtoint(buf, 10, &val))
		return -EINVAL;
	if (val < SC_MIN_GAIN)
		val = SC_MIN_GAIN;
	else if (val > SC_MAX_GAIN)
		val = SC_MAX_GAIN;

	WRITE_ONCE(earpiece_gain, val);
	bolero_sc_push_reg(BOLERO_CDC_RX_RX0_RX_VOL_CTL,
			   raw_rx0_vol, READ_ONCE(headphone_gain_l) + val);
	return count;
}

static ssize_t mic_gain_show(struct kobject *kobj,
			     struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", READ_ONCE(mic_gain));
}

static ssize_t mic_gain_store(struct kobject *kobj,
			      struct kobj_attribute *attr,
			      const char *buf, size_t count)
{
	int val;

	if (kstrtoint(buf, 10, &val))
		return -EINVAL;
	if (val < SC_MIN_GAIN)
		val = SC_MIN_GAIN;
	else if (val > SC_MAX_GAIN)
		val = SC_MAX_GAIN;

	WRITE_ONCE(mic_gain, val);
	bolero_sc_push_reg(BOLERO_CDC_TX0_TX_VOL_CTL, raw_tx0_vol, val);
	bolero_sc_push_reg(BOLERO_CDC_TX1_TX_VOL_CTL, raw_tx1_vol, val);
	return count;
}

static ssize_t cameramic_gain_show(struct kobject *kobj,
				   struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", READ_ONCE(cameramic_gain));
}

static ssize_t cameramic_gain_store(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int val;

	if (kstrtoint(buf, 10, &val))
		return -EINVAL;
	if (val < SC_MIN_GAIN)
		val = SC_MIN_GAIN;
	else if (val > SC_MAX_GAIN)
		val = SC_MAX_GAIN;

	WRITE_ONCE(cameramic_gain, val);
	bolero_sc_push_reg(BOLERO_CDC_TX2_TX_VOL_CTL, raw_tx2_vol, val);
	bolero_sc_push_reg(BOLERO_CDC_TX3_TX_VOL_CTL, raw_tx3_vol, val);
	return count;
}

static ssize_t version_show(struct kobject *kobj,
			    struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", SOUND_CONTROL_VERSION);
}

static struct kobj_attribute sc_attr_headphone_gain =
	__ATTR(headphone_gain, 0644, headphone_gain_show, headphone_gain_store);
static struct kobj_attribute sc_attr_speaker_gain =
	__ATTR(speaker_gain, 0644, speaker_gain_show, speaker_gain_store);
static struct kobj_attribute sc_attr_earpiece_gain =
	__ATTR(earpiece_gain, 0644, earpiece_gain_show, earpiece_gain_store);
static struct kobj_attribute sc_attr_mic_gain =
	__ATTR(mic_gain, 0644, mic_gain_show, mic_gain_store);
static struct kobj_attribute sc_attr_cameramic_gain =
	__ATTR(cameramic_gain, 0644, cameramic_gain_show, cameramic_gain_store);
static struct kobj_attribute sc_attr_version = __ATTR_RO(version);

static struct attribute *sound_control_attrs[] = {
	&sc_attr_headphone_gain.attr,
	&sc_attr_speaker_gain.attr,
	&sc_attr_earpiece_gain.attr,
	&sc_attr_mic_gain.attr,
	&sc_attr_cameramic_gain.attr,
	&sc_attr_version.attr,
	NULL
};

static const struct attribute_group sound_control_attr_group = {
	.attrs = sound_control_attrs,
};

void bolero_sc_init(struct bolero_priv *priv)
{
	int ret;

	WRITE_ONCE(sc_bolero_priv, priv);
	if (sound_control_kobj)
		return;

	sound_control_kobj = kobject_create_and_add("sound_control", kernel_kobj);
	if (!sound_control_kobj)
		return;

	ret = sysfs_create_group(sound_control_kobj, &sound_control_attr_group);
	if (ret) {
		kobject_put(sound_control_kobj);
		sound_control_kobj = NULL;
	}
}
