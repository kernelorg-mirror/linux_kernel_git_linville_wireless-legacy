/*
 * Wireless configuration interface internals.
 *
 * Copyright 2006 Johannes Berg <johannes@sipsolutions.net>
 */
#ifndef __NET_WIRELESS_CORE_H
#define __NET_WIRELESS_CORE_H
#include <net/cfg80211.h>
#include <linux/mutex.h>
#include <linux/list.h>
#include <net/genetlink.h>
#include <linux/module.h>

struct cfg80211_registered_driver {
	struct cfg80211_ops *ops;
	int wiphy;
	void *priv;
	struct list_head list;
	/* we hold this mutex during any call so that
	 * we cannot do multiple calls at once, and also
	 * to avoid the deregister call to proceed while
	 * any call is in progress */
	struct mutex mtx;

#ifdef CONFIG_CFG80211_WEXT_COMPAT
	/* wext compat */
	struct cfg80211_config *wext_pending_config;
#endif
};

extern struct mutex cfg80211_drv_mutex;
extern struct list_head cfg80211_drv_list;

/*
 * This function returns a pointer to the driver
 * that the genl_info item that is passed refers to.
 * If successful, it returns non-NULL and also locks
 * the driver's mutex!
 *
 * This means that you need to call cfg80211_put_drv()
 * before being allowed to acquire &cfg80211_drv_mutex!
 *
 * This is necessary because we need to lock the global
 * mutex to get an item off the list safely, and then
 * we lock the drv mutex so it doesn't go away under us.
 *
 * We don't want to keep cfg80211_drv_mutex locked
 * for all the time in order to allow requests on
 * other interfaces to go through at the same time.
 *
 * The result of this can be a PTR_ERR and hence must
 * be checked with IS_ERR() for errors.
 */
extern struct cfg80211_registered_driver *
cfg80211_get_drv_from_info(struct genl_info *info);

/* identical to cfg80211_get_drv_from_info but only operate on ifindex */
extern struct cfg80211_registered_driver *
cfg80211_get_drv_from_ifindex(int ifindex);

extern void cfg80211_put_drv(struct cfg80211_registered_driver *drv);

#endif /* __NET_WIRELESS_CORE_H */
