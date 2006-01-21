/*
 * Copyright (c) 2006 Jiri Benc <jbenc@suse.cz>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/if.h>
#include <linux/if_ether.h>
#include <linux/interrupt.h>
#include <linux/netdevice.h>
#include <linux/rtnetlink.h>
#include <net/d80211.h>
#include "ieee80211_i.h"

#define to_ieee80211_local(class)	container_of(class, struct ieee80211_local, class_dev)


static ssize_t store_add_iface(struct class_device *dev,
			       const char *buf, size_t len)
{
	struct ieee80211_local *local = to_ieee80211_local(dev);
	int res;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (len > IFNAMSIZ)
		return -EINVAL;
	/* Cannot call ieee80211_if_add_sta() with 'locked' parameter equal
	 * to zero as it would lead to call to register_netdev() and
	 * interpreting '%d' character in an interface name. */
	rtnl_lock();
	res = ieee80211_if_add_sta(local->mdev, buf, 1);
	rtnl_unlock();
	return res < 0 ? res : len;
}

static ssize_t store_remove_iface(struct class_device *dev,
				  const char *buf, size_t len)
{
	struct ieee80211_local *local = to_ieee80211_local(dev);
	int res;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (len > IFNAMSIZ)
		return -EINVAL;
	res = ieee80211_if_remove_sta(local->mdev, buf, 0);
	return res < 0 ? res : len;
}

static ssize_t show_max_iface_count(struct class_device *dev,
				    char *buf)
{
	struct ieee80211_local *local = to_ieee80211_local(dev);

	return sprintf(buf, "%d\n", local->conf.bss_count);
}

static ssize_t store_max_iface_count(struct class_device *dev,
				     const char *buf, size_t len)
{
	struct ieee80211_local *local = to_ieee80211_local(dev);
	unsigned long new_count;
	char *endp;
	int res;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	new_count = simple_strtoul(buf, &endp, 0);
	if (endp == buf)
		return -EINVAL;
	rtnl_lock();
	res = ieee80211_set_bss_count(local->mdev, new_count, NULL);
	rtnl_unlock();
	return res < 0 ? res : len;
}

#ifdef CONFIG_HOTPLUG
static int ieee80211_uevent(struct class_device *cd, char **envp,
			    int num_envp, char *buf, int size)
{
	struct ieee80211_local *local = to_ieee80211_local(cd);

	if (num_envp < 2)
		return -ENOMEM;
	envp[0] = buf;
	if (snprintf(buf, size, "IEEE80211_DEV=phy%d",
		     local->dev_index) + 1 >= size)
		return -ENOMEM;
	envp[1] = NULL;
	return 0;
}
#endif

static struct class_device_attribute ieee80211_class_dev_attrs[] = {
	__ATTR(add_iface, S_IWUSR, NULL, store_add_iface),
	__ATTR(remove_iface, S_IWUSR, NULL, store_remove_iface),
	__ATTR(max_iface_count, S_IRUGO | S_IWUSR,
	       show_max_iface_count, store_max_iface_count),
};

static struct class ieee80211_class = {
	.name = "ieee80211",
	.class_dev_attrs = ieee80211_class_dev_attrs,
#ifdef CONFIG_HOTPLUG
	.uevent = ieee80211_uevent,
#endif
};

int ieee80211_register_sysfs(struct ieee80211_local *local)
{
	local->class_dev.class = &ieee80211_class;
	local->class_dev.class_data = local;
	snprintf(local->class_dev.class_id, BUS_ID_SIZE,
		 "phy%d", local->dev_index);
	return class_device_register(&local->class_dev);
}

void ieee80211_unregister_sysfs(struct ieee80211_local *local)
{
	class_device_del(&local->class_dev);
}

int ieee80211_sysfs_init(void)
{
	return class_register(&ieee80211_class);
}

void ieee80211_sysfs_deinit(void)
{
	class_unregister(&ieee80211_class);
}
