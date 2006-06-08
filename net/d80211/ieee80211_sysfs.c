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
#include <linux/interrupt.h>
#include <linux/netdevice.h>
#include <linux/rtnetlink.h>
#include <net/d80211.h>
#include "ieee80211_i.h"

#define to_ieee80211_local(class)	container_of(class, struct ieee80211_local, class_dev)

static inline int rtnl_lock_local(struct ieee80211_local *local)
{
	rtnl_lock();
	if (unlikely(local->reg_state != IEEE80211_DEV_REGISTERED)) {
		rtnl_unlock();
		return -ENODEV;
	}
	return 0;
}

static ssize_t store_add_iface(struct class_device *dev,
			       const char *buf, size_t len)
{
	struct ieee80211_local *local = to_ieee80211_local(dev);
	struct net_device *new_dev;
	int res;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (len > IFNAMSIZ)
		return -EINVAL;
	res = rtnl_lock_local(local);
	if (res)
		return res;
	res = ieee80211_if_add(local->mdev, buf, 0, &new_dev);
	if (res == 0)
		ieee80211_if_set_type(new_dev, IEEE80211_IF_TYPE_STA);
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
	res = rtnl_lock_local(local);
	if (res)
		return res;
	res = ieee80211_if_remove(local->mdev, buf, -1);
	rtnl_unlock();
	return res < 0 ? res : len;
}

static void ieee80211_class_dev_release(struct class_device *dev)
{
	ieee80211_release_hw(to_ieee80211_local(dev));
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
	{}
};

static struct class ieee80211_class = {
	.name = "ieee80211",
	.class_dev_attrs = ieee80211_class_dev_attrs,
	.release = ieee80211_class_dev_release,
#ifdef CONFIG_HOTPLUG
	.uevent = ieee80211_uevent,
#endif
};

void ieee80211_dev_sysfs_init(struct ieee80211_local *local)
{
	local->class_dev.class = &ieee80211_class;
	local->class_dev.class_data = local;
	class_device_initialize(&local->class_dev);
}

void ieee80211_dev_sysfs_put(struct ieee80211_local *local)
{
	class_device_put(&local->class_dev);
}

int ieee80211_dev_sysfs_add(struct ieee80211_local *local)
{
	snprintf(local->class_dev.class_id, BUS_ID_SIZE,
		 "phy%d", local->dev_index);
	return class_device_add(&local->class_dev);
}

void ieee80211_dev_sysfs_del(struct ieee80211_local *local)
{
	class_device_del(&local->class_dev);
}

int ieee80211_sysfs_add_netdevice(struct net_device *dev)
{
	struct ieee80211_local *local = dev->ieee80211_ptr;

	return sysfs_create_link(&dev->class_dev.kobj, &local->class_dev.kobj,
				 "wiphy");
}

void ieee80211_sysfs_remove_netdevice(struct net_device *dev)
{
	sysfs_remove_link(&dev->class_dev.kobj, "wiphy");
}

int ieee80211_sysfs_init(void)
{
	return class_register(&ieee80211_class);
}

void ieee80211_sysfs_deinit(void)
{
	class_unregister(&ieee80211_class);
}
