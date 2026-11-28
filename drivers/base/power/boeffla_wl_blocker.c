// SPDX-License-Identifier: GPL-2.0
/*
 * Boeffla Generic Wakelock Blocker v1.1.0
 * Original Author: AndiP71 (Lord Boeffla)
 * Adapted with IRQ-safe raw_spinlock for Linux 4.14 (davinci)
 */

#include <linux/module.h>
#include <linux/device.h>
#include <linux/miscdevice.h>
#include <linux/printk.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include "boeffla_wl_blocker.h"

static char list_wl[LENGTH_LIST_WL] = {0};
static char list_wl_default[LENGTH_LIST_WL_DEFAULT] = LIST_WL_DEFAULT;
static char list_wl_search[LENGTH_LIST_WL_SEARCH];
static bool wl_blocker_active = true;
static bool wl_blocker_debug;
static DEFINE_RAW_SPINLOCK(wl_blocker_lock);

static void build_search_string(void)
{
	unsigned long flags;
	char buf[LENGTH_LIST_WL_SEARCH];
	size_t len = 0;

	memset(buf, 0, sizeof(buf));
	if (list_wl[0] == '\0' && list_wl_default[0] == '\0') {
		raw_spin_lock_irqsave(&wl_blocker_lock, flags);
		list_wl_search[0] = '\0';
		wl_blocker_active = false;
		raw_spin_unlock_irqrestore(&wl_blocker_lock, flags);
		return;
	}

	len = scnprintf(buf, sizeof(buf), ";");
	if (list_wl[0] != '\0')
		len += scnprintf(buf + len, sizeof(buf) - len, "%s;", list_wl);
	if (list_wl_default[0] != '\0')
		len += scnprintf(buf + len, sizeof(buf) - len, "%s;", list_wl_default);

	raw_spin_lock_irqsave(&wl_blocker_lock, flags);
	memcpy(list_wl_search, buf, sizeof(list_wl_search));
	wl_blocker_active = true;
	raw_spin_unlock_irqrestore(&wl_blocker_lock, flags);
}

bool boeffla_wl_blocker_is_blocked(const char *name)
{
	char needle[128];
	unsigned long flags;
	bool blocked = false;
	size_t nlen;

	if (!READ_ONCE(wl_blocker_active) || !name || name[0] == '\0')
		return false;

	nlen = strlen(name);
	if (nlen + 3 > sizeof(needle))
		return false;

	needle[0] = ';';
	memcpy(needle + 1, name, nlen);
	needle[nlen + 1] = ';';
	needle[nlen + 2] = '\0';

	raw_spin_lock_irqsave(&wl_blocker_lock, flags);
	if (wl_blocker_active && strstr(list_wl_search, needle))
		blocked = true;
	raw_spin_unlock_irqrestore(&wl_blocker_lock, flags);

	if (unlikely(blocked && READ_ONCE(wl_blocker_debug)))
		pr_info_ratelimited("Boeffla WL blocker: %s blocked\n", name);

	return blocked;
}

static ssize_t wakelock_blocker_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", list_wl);
}

static ssize_t wakelock_blocker_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t n)
{
	size_t len = n;

	if (len >= LENGTH_LIST_WL)
		return -EINVAL;

	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
		len--;

	memset(list_wl, 0, sizeof(list_wl));
	if (len > 0)
		memcpy(list_wl, buf, len);

	build_search_string();
	return n;
}

static ssize_t wakelock_blocker_default_show(struct device *dev,
					     struct device_attribute *attr,
					     char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", list_wl_default);
}

static ssize_t wakelock_blocker_default_store(struct device *dev,
					       struct device_attribute *attr,
					       const char *buf, size_t n)
{
	size_t len = n;

	if (len >= LENGTH_LIST_WL_DEFAULT)
		return -EINVAL;

	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
		len--;

	memset(list_wl_default, 0, sizeof(list_wl_default));
	if (len > 0)
		memcpy(list_wl_default, buf, len);

	build_search_string();
	return n;
}

static ssize_t debug_show(struct device *dev,
			  struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "Debug status: %d\n\nUser list: %s\nDefault list: %s\nSearch list: %s\nActive: %d\n",
			 READ_ONCE(wl_blocker_debug), list_wl,
			 list_wl_default, list_wl_search,
			 READ_ONCE(wl_blocker_active));
}

static ssize_t debug_store(struct device *dev,
			   struct device_attribute *attr,
			   const char *buf, size_t count)
{
	unsigned int val = 0;

	if (kstrtouint(buf, 10, &val))
		return -EINVAL;

	WRITE_ONCE(wl_blocker_debug, !!val);
	return count;
}

static ssize_t version_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s\n", BOEFFLA_WL_BLOCKER_VERSION);
}

static DEVICE_ATTR_RW(wakelock_blocker);
static DEVICE_ATTR_RW(wakelock_blocker_default);
static DEVICE_ATTR_RW(debug);
static DEVICE_ATTR_RO(version);

static struct attribute *boeffla_wl_blocker_attrs[] = {
	&dev_attr_wakelock_blocker.attr,
	&dev_attr_wakelock_blocker_default.attr,
	&dev_attr_debug.attr,
	&dev_attr_version.attr,
	NULL
};

static const struct attribute_group boeffla_wl_blocker_group = {
	.attrs = boeffla_wl_blocker_attrs,
};

static struct miscdevice boeffla_wl_blocker_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "boeffla_wakelock_blocker",
};

static int __init boeffla_wl_blocker_init(void)
{
	int ret;

	build_search_string();
	ret = misc_register(&boeffla_wl_blocker_device);
	if (ret) {
		pr_err("Boeffla WL blocker: failed to register misc device (%d)\n", ret);
		return ret;
	}

	ret = sysfs_create_group(&boeffla_wl_blocker_device.this_device->kobj,
				 &boeffla_wl_blocker_group);
	if (ret) {
		misc_deregister(&boeffla_wl_blocker_device);
		return ret;
	}

	return 0;
}
late_initcall(boeffla_wl_blocker_init);
