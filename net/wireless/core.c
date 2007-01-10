/*
 * This is the new wireless configuration interface.
 *
 * Copyright 2006 Johannes Berg <johannes@sipsolutions.net>
 */

#include "core.h"
#include "nl80211.h"
#include <linux/if.h>
#include <linux/module.h>
#include <linux/err.h>
#include <net/genetlink.h>
#include <net/cfg80211.h>
#include <linux/mutex.h>
#include <linux/list.h>

MODULE_AUTHOR("Johannes Berg");
MODULE_LICENSE("GPL");

/* RCU might be appropriate here since we usually
 * only read the list, and that can happen quite
 * often because we need to do it for each command */
LIST_HEAD(cfg80211_drv_list);
DEFINE_MUTEX(cfg80211_drv_mutex);
static int wiphy_counter;

/* requires nl80211_drv_mutex to be held! */
static struct cfg80211_registered_driver *cfg80211_drv_by_priv(void *priv)
{
	struct cfg80211_registered_driver *result = NULL, *drv;

	if (!priv)
		return NULL;

	list_for_each_entry(drv, &cfg80211_drv_list, list) {
		if (drv->priv == priv) {
			result = drv;
			break;
		}
	}

	return result;
}

/* requires cfg80211_drv_mutex to be held! */
static struct cfg80211_registered_driver *cfg80211_drv_by_wiphy(int wiphy)
{
	struct cfg80211_registered_driver *result = NULL, *drv;

	list_for_each_entry(drv, &cfg80211_drv_list, list) {
		if (drv->wiphy == wiphy) {
			result = drv;
			break;
		}
	}

	return result;
}

/* requires cfg80211_drv_mutex to be held! */
static struct cfg80211_registered_driver *
__cfg80211_drv_from_info(struct genl_info *info)
{
	int ifindex;
	struct cfg80211_registered_driver *bywiphy = NULL, *byifidx = NULL;
	struct net_device *dev;
	int err = -EINVAL;

	if (info->attrs[NL80211_ATTR_WIPHY]) {
		bywiphy = cfg80211_drv_by_wiphy(
				nla_get_u32(info->attrs[NL80211_ATTR_WIPHY]));
		err = -ENODEV;
	}

	if (info->attrs[NL80211_ATTR_IFINDEX]) {
		ifindex = nla_get_u32(info->attrs[NL80211_ATTR_IFINDEX]);
		dev = dev_get_by_index(ifindex);
		if (dev) {
			byifidx = cfg80211_drv_by_priv(dev->ieee80211_ptr);
			dev_put(dev);
		}
		err = -ENODEV;
	}

	if (bywiphy && byifidx) {
		if (bywiphy != byifidx)
			return ERR_PTR(-EINVAL);
		else
			return bywiphy; /* == byifidx */
	}
	if (bywiphy)
		return bywiphy;

	if (byifidx)
		return byifidx;

	return ERR_PTR(err);
}

struct cfg80211_registered_driver *
cfg80211_get_drv_from_info(struct genl_info *info)
{
	struct cfg80211_registered_driver *drv;

	mutex_lock(&cfg80211_drv_mutex);
	drv = __cfg80211_drv_from_info(info);

	/* if it is not an error we grab the lock on
	 * it to assure it won't be going away while
	 * we operate on it */
	if (!IS_ERR(drv))
		mutex_lock(&drv->mtx);

	mutex_unlock(&cfg80211_drv_mutex);

	return drv;
}

/* wext will need this */
struct cfg80211_registered_driver *
cfg80211_get_drv_from_ifindex(int ifindex)
{
	struct cfg80211_registered_driver *drv = ERR_PTR(-ENODEV);
	struct net_device *dev;

	mutex_lock(&cfg80211_drv_mutex);
	dev = dev_get_by_index(ifindex);
	if (!dev)
		goto out;
	drv = cfg80211_drv_by_priv(dev->ieee80211_ptr);
	if (drv)
		mutex_lock(&drv->mtx);
	else
		drv = ERR_PTR(-ENOSYS);
	dev_put(dev);
 out:
	mutex_unlock(&cfg80211_drv_mutex);
	return drv;
}

void cfg80211_put_drv(struct cfg80211_registered_driver *drv)
{
	BUG_ON(IS_ERR(drv));
	mutex_unlock(&drv->mtx);
}

/* exported functions */

int cfg80211_register(struct cfg80211_ops *ops, void *priv)
{
	struct cfg80211_registered_driver *drv;
	int res;

	if (!priv || !ops->list_interfaces)
		return -EINVAL;

	mutex_lock(&cfg80211_drv_mutex);

	if (cfg80211_drv_by_priv(priv)) {
		res = -EALREADY;
		goto out_unlock;
	}

	drv = kzalloc(sizeof(struct cfg80211_registered_driver), GFP_KERNEL);
	if (!drv) {
		res = -ENOMEM;
		goto out_unlock;
	}

	drv->ops = ops;
	drv->priv = priv;

	if (unlikely(wiphy_counter<0)) {
		/* ugh, wrapped! */
		kfree(drv);
		res = -ENOSPC;
		goto out_unlock;
	}
	mutex_init(&drv->mtx);
	drv->wiphy = wiphy_counter;
	list_add(&drv->list, &cfg80211_drv_list);
	/* return wiphy number */
	res = drv->wiphy;

	/* now increase counter for the next time */
	wiphy_counter++;

 out_unlock:
	mutex_unlock(&cfg80211_drv_mutex);
	return res;
}
EXPORT_SYMBOL_GPL(cfg80211_register);

void cfg80211_unregister(void *priv)
{
	struct cfg80211_registered_driver *drv;

	mutex_lock(&cfg80211_drv_mutex);
	drv = cfg80211_drv_by_priv(priv);
	if (!drv) {
		printk(KERN_ERR "deregistering cfg80211 backend that "
		       " was never registered!\n");
		mutex_unlock(&cfg80211_drv_mutex);
		return;
	}

	/* hold registered driver mutex during list removal as well
	 * to make sure no commands are in progress at the moment */
	mutex_lock(&drv->mtx);
	list_del(&drv->list);
	mutex_unlock(&drv->mtx);

	mutex_unlock(&cfg80211_drv_mutex);

	mutex_destroy(&drv->mtx);
	kfree(drv);
}
EXPORT_SYMBOL_GPL(cfg80211_unregister);

/* module initialisation/exit functions */

static int cfg80211_init(void)
{
#ifdef CONFIG_CFG80211_WEXT_COMPAT
	cfg80211_core_ops.get_drv_from_ifidx = cfg80211_get_drv_from_ifindex;
	cfg80211_core_ops.put_drv = cfg80211_put_drv;
	cfg80211_core_ops.module = THIS_MODULE;
	cfg80211_core_ops.loaded = 1;
#endif
	return nl80211_init();
}

static void cfg80211_exit(void)
{
#ifdef CONFIG_CFG80211_WEXT_COMPAT
	cfg80211_core_ops.loaded = 0;
	cfg80211_core_ops.module = NULL;
	cfg80211_core_ops.get_drv_from_ifidx = NULL;
	cfg80211_core_ops.put_drv = NULL;
#endif
	nl80211_exit();
}

module_init(cfg80211_init);
module_exit(cfg80211_exit);
