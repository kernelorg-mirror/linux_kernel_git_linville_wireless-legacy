/*
 * wireless extensions compatibility for cfg80211.
 *
 * Lots of code from the original wireless.c:
 * Copyright 1997-2006	Jean Tourrilhes <jt@hpl.hp.com>
 *
 * Copyright 2006	Johannes Berg <johannes@sipsolutions.net>
 *
 * GPLv2.
 *
 * Theory of operation, so to speak:
 *
 * To implement compatibility, I added a new field to struct net_device
 * that contains the pending configuration structure. This is dynamically
 * allocated when needed and freed when committed.
 *
 * Commit is done some time after the last parameter was changed
 * (with each parameter change simply (re-)schedule a timer) or
 * if explicitly asked for. This is probably not what most people
 * would expect, but perfectly fine in the WE API.
 *
 * NB: we leak memory if the user
 *      - changes some settings
 *      - quickly rmmod's the module so that the net device is destroyed
 * Since only root can do it and I don't see a way to hook into
 * the net device's destruction... tough.
 *
 * NB2: Note that each of the wrappers should check if the cfg80211
 * user provides the command, and for configure() it must also check
 * if that parameter can be set or not via get_config_valid()
 *
 * NB3: It's really bad that we can't report an error from the timer-
 * based commit... Hopefully get_config_valid() can catch everything?
 *
 * see set_essid for an example
 *
 * another question I just thought about.. does wext expect to see
 * the new config even if it wasn't committed... if so, we need to
 * look at the pending config in various _get_ calls...
 */

#include <linux/types.h>
#include <linux/netdevice.h>
#include <linux/rtnetlink.h>
#include <linux/if_arp.h>
#include <linux/etherdevice.h>
#include <linux/wireless.h>
#include <net/iw_handler.h>
#include <net/netlink.h>
#include <asm/uaccess.h>
#include <net/cfg80211.h>

#include "core.h"
#include "wext.h"

/* The cfg80211 driver assigns callbacks in this
 * if it is loaded. If not, then we can't config
 * anything anyway... */
struct cfg80211_core_ops cfg80211_core_ops;
EXPORT_SYMBOL_GPL(cfg80211_core_ops);

static struct cfg80211_registered_driver *cfg80211_wx_setup(int ifindex)
{
	if (!cfg80211_core_ops.loaded)
		return ERR_PTR(-ENOSYS);
	if (!try_module_get(cfg80211_core_ops.module))
		return ERR_PTR(-ENOSYS);

	return cfg80211_core_ops.get_drv_from_ifidx(ifindex);
}

static void cfg80211_wx_teardown(struct cfg80211_registered_driver *drv)
{
	if (!IS_ERR(drv))
		cfg80211_core_ops.put_drv(drv);
	module_put(cfg80211_core_ops.module);
}

/* internal API: use this function when changing
 * some parameter that needs to be committed */
static void cfg80211_wx_start_commit_timer(int ifindex)
{
	/* TODO:
	 * start a timer associate with this interface
	 * and then when it expires commit the pending
	 * data...
	 * This function must be callable when the timer
	 * is already running, and the timer must
	 * be able to deal with an unassigned
	 * dev->cfg80211_wext_pending_config pointer
	 * as well as taking the rtnl lock (due to wext)! */
}

static void cfg80211_ensure_netdev_pending_cfg(struct net_device *dev)
{
	struct cfg80211_config *cfg = dev->cfg80211_wext_pending_config;
	if (!cfg) {
		cfg = kmalloc(sizeof(*cfg)+32, GFP_KERNEL);
		cfg->ssid = (char*)cfg + sizeof(*cfg);
		dev->cfg80211_wext_pending_config = cfg;
	}
}

/* operations we implement. whew, I machine-generated these */
static int cfg80211_wx_set_commit(struct net_device *net_dev,
				  struct iw_request_info *info,
				  union iwreq_data *data,
				  char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	if (!net_dev->cfg80211_wext_pending_config) {
		err = 0;
		goto out;
	}

	err = drv->ops->configure(drv->priv, net_dev,
				  net_dev->cfg80211_wext_pending_config);

	kfree(net_dev->cfg80211_wext_pending_config);
	net_dev->cfg80211_wext_pending_config = NULL;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_name(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_nwid(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_nwid(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_freq(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_freq(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_mode(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_mode(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_sens(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_sens(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_range(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_range(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_ap(struct net_device *net_dev,
			      struct iw_request_info *info,
			      union iwreq_data *data,
			      char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	/* SIOCSIWAP
	 *   -> if bssid is all-ones: set roaming to kernel, reassociate
	 *   -> if bssid is all-zeroes: set roaming to kernel
	 *   -> otherwise: set roaming to userspace, set bssid
	 */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_ap(struct net_device *net_dev,
			      struct iw_request_info *info,
			      union iwreq_data *data,
			      char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	/* SIOCGIWAP
	 *   -> get association parameters and fill return bssid appropriately
	 */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_mlme(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_waplist(struct net_device *net_dev,
				   struct iw_request_info *info,
				   union iwreq_data *data,
				   char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_scan(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_scan(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_essid(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;
	struct cfg80211_config *cfg;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	err = -EINVAL;
	if (!drv->ops->configure || !drv->ops->get_config_valid)
		goto out;
	if (!(drv->ops->get_config_valid(drv->priv, net_dev)
			& CFG80211_CFG_VALID_SSID))
		goto out;

	cfg80211_ensure_netdev_pending_cfg(net_dev);
	cfg = net_dev->cfg80211_wext_pending_config;
	if (!cfg) {
		err = -ENOMEM;
		goto out;
	}

	memcpy(cfg->ssid, extra, data->essid.length);
	cfg->ssid_len = data->essid.length;
	cfg->valid |= CFG80211_CFG_VALID_SSID;

	cfg80211_wx_start_commit_timer(net_dev->ifindex);
	err = 0;
 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_essid(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_rate(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_rate(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_rts(struct net_device *net_dev,
			       struct iw_request_info *info,
			       union iwreq_data *data,
			       char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_rts(struct net_device *net_dev,
			       struct iw_request_info *info,
			       union iwreq_data *data,
			       char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_frag(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_frag(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_txpow(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_txpow(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_retry(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_retry(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_encode(struct net_device *net_dev,
				  struct iw_request_info *info,
				  union iwreq_data *data,
				  char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_encode(struct net_device *net_dev,
				  struct iw_request_info *info,
				  union iwreq_data *data,
				  char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_power(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_power(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_genie(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_genie(struct net_device *net_dev,
				 struct iw_request_info *info,
				 union iwreq_data *data,
				 char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_auth(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_auth(struct net_device *net_dev,
			        struct iw_request_info *info,
			        union iwreq_data *data,
			        char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_encodeext(struct net_device *net_dev,
				     struct iw_request_info *info,
				     union iwreq_data *data,
				     char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_get_encodeext(struct net_device *net_dev,
				     struct iw_request_info *info,
				     union iwreq_data *data,
				     char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}

static int cfg80211_wx_set_wpmksa(struct net_device *net_dev,
				  struct iw_request_info *info,
				  union iwreq_data *data,
				  char *extra)
{
	struct cfg80211_registered_driver *drv;
	int err;

	drv = cfg80211_wx_setup(net_dev->ifindex);
	if (IS_ERR(drv)) {
		err = PTR_ERR(drv);
		goto out;
	}

	/* TODO: DO SOMETHING */
	err = -ENOSYS;

 out:
	cfg80211_wx_teardown(drv);
	return err;
}



/* operations array */
#ifdef WX
# undef WX
#endif
#define WX(ioctl)  [(ioctl) - SIOCIWFIRST]
static const iw_handler cfg80211_wx_handlers[] = {
	WX(SIOCSIWCOMMIT)	= cfg80211_wx_set_commit,
	WX(SIOCGIWNAME)		= cfg80211_wx_get_name,
	WX(SIOCSIWNWID)		= cfg80211_wx_set_nwid,
	WX(SIOCGIWNWID)		= cfg80211_wx_get_nwid,
	WX(SIOCSIWFREQ)		= cfg80211_wx_set_freq,
	WX(SIOCGIWFREQ)		= cfg80211_wx_get_freq,
	WX(SIOCSIWMODE)		= cfg80211_wx_set_mode,
	WX(SIOCGIWMODE)		= cfg80211_wx_get_mode,
	WX(SIOCSIWSENS)		= cfg80211_wx_set_sens,
	WX(SIOCGIWSENS)		= cfg80211_wx_get_sens,
	WX(SIOCSIWRANGE)	= cfg80211_wx_set_range,
	WX(SIOCGIWRANGE)	= cfg80211_wx_get_range,
	WX(SIOCSIWAP)		= cfg80211_wx_set_ap,
	WX(SIOCGIWAP)		= cfg80211_wx_get_ap,
	WX(SIOCSIWMLME)		= cfg80211_wx_set_mlme,
	WX(SIOCGIWAPLIST)	= cfg80211_wx_get_waplist,
	WX(SIOCSIWSCAN)		= cfg80211_wx_set_scan,
	WX(SIOCGIWSCAN)		= cfg80211_wx_get_scan,
	WX(SIOCSIWESSID)	= cfg80211_wx_set_essid,
	WX(SIOCGIWESSID)	= cfg80211_wx_get_essid,
	WX(SIOCSIWRATE)		= cfg80211_wx_set_rate,
	WX(SIOCGIWRATE)		= cfg80211_wx_get_rate,
	WX(SIOCSIWRTS)		= cfg80211_wx_set_rts,
	WX(SIOCGIWRTS)		= cfg80211_wx_get_rts,
	WX(SIOCSIWFRAG)		= cfg80211_wx_set_frag,
	WX(SIOCGIWFRAG)		= cfg80211_wx_get_frag,
	WX(SIOCSIWTXPOW)	= cfg80211_wx_set_txpow,
	WX(SIOCGIWTXPOW)	= cfg80211_wx_get_txpow,
	WX(SIOCSIWRETRY)	= cfg80211_wx_set_retry,
	WX(SIOCGIWRETRY)	= cfg80211_wx_get_retry,
	WX(SIOCSIWENCODE)	= cfg80211_wx_set_encode,
	WX(SIOCGIWENCODE)	= cfg80211_wx_get_encode,
	WX(SIOCSIWPOWER)	= cfg80211_wx_set_power,
	WX(SIOCGIWPOWER)	= cfg80211_wx_get_power,
	WX(SIOCSIWGENIE)	= cfg80211_wx_set_genie,
	WX(SIOCGIWGENIE)	= cfg80211_wx_get_genie,
	WX(SIOCSIWAUTH)		= cfg80211_wx_set_auth,
	WX(SIOCGIWAUTH)		= cfg80211_wx_get_auth,
	WX(SIOCSIWENCODEEXT)	= cfg80211_wx_set_encodeext,
	WX(SIOCGIWENCODEEXT)	= cfg80211_wx_get_encodeext,
	WX(SIOCSIWPMKSA)	= cfg80211_wx_set_wpmksa,
};

/* dummy so I didn't have to change that much code... */
static iw_handler get_handler(struct net_device *dev, unsigned int cmd)
{
	int idx = cmd - SIOCIWFIRST;
	if (idx < ARRAY_SIZE(cfg80211_wx_handlers))
		return cfg80211_wx_handlers[idx];
	return NULL;
}

/*
 * this is sort of backwards and wouldn't need to call
 * get_wireless_stats, but it was easier to just copy the code...
 */
static int iw_handler_get_iwstats(struct net_device *		dev,
				  struct iw_request_info *	info,
				  union iwreq_data *		wrqu,
				  char *			extra)
{
	/* Get stats from the driver */
	struct iw_statistics stats_buf;
	struct iw_statistics *stats;

	stats = get_wireless_stats(dev, &stats_buf);
	if (stats != (struct iw_statistics *) NULL) {

		/* Copy statistics to extra */
		memcpy(extra, stats, sizeof(struct iw_statistics));
		wrqu->data.length = sizeof(struct iw_statistics);

		/* Check if we need to clear the updated flag */
		if(wrqu->data.flags != 0)
			stats->qual.updated &= ~IW_QUAL_ALL_UPDATED;
		return 0;
	} else
		return -EOPNOTSUPP;
}

#ifdef CONFIG_CFG80211_WEXTNL_COMPAT
/*
 * Wrapper to call a standard Wireless Extension GET handler.
 * We do various checks and call the handler with the proper args.
 */
static int rtnetlink_standard_get(struct net_device *	dev,
				  struct iw_event *	request,
				  int			request_len,
				  iw_handler		handler,
				  char **		p_buf,
				  int *			p_len)
{
	const struct iw_ioctl_description *	descr = NULL;
	unsigned int				cmd;
	union iwreq_data *			wrqu;
	int					hdr_len;
	struct iw_request_info			info;
	char *					buffer = NULL;
	int					buffer_size = 0;
	int					ret = -EINVAL;

	/* Get the description of the Request */
	cmd = request->cmd;
	if((cmd - SIOCIWFIRST) >= standard_ioctl_num)
		return -EOPNOTSUPP;
	descr = &(standard_ioctl[cmd - SIOCIWFIRST]);

	/* Check if wrqu is complete */
	hdr_len = event_type_size[descr->header_type];
	if(request_len < hdr_len)
		return -EINVAL;

	/* Prepare the call */
	info.cmd = cmd;
	info.flags = 0;

	/* Check if we have extra data in the reply or not */
	if(descr->header_type != IW_HEADER_TYPE_POINT) {

		/* Create the kernel buffer that we will return.
		 * It's at an offset to match the TYPE_POINT case... */
		buffer_size = request_len + IW_EV_POINT_OFF;
		buffer = kmalloc(buffer_size, GFP_KERNEL);
		if (buffer == NULL) {
			return -ENOMEM;
		}
		/* Copy event data */
		memcpy(buffer + IW_EV_POINT_OFF, request, request_len);
		/* Use our own copy of wrqu */
		wrqu = (union iwreq_data *) (buffer + IW_EV_POINT_OFF
					     + IW_EV_LCP_LEN);

		/* No extra arguments. Trivial to handle */
		ret = handler(dev, &info, wrqu, NULL);

	} else {
		union iwreq_data	wrqu_point;
		char *			extra = NULL;
		int			extra_size = 0;

		/* Get a temp copy of wrqu (skip pointer) */
		memcpy(((char *) &wrqu_point) + IW_EV_POINT_OFF,
		       ((char *) request) + IW_EV_LCP_LEN,
		       IW_EV_POINT_LEN - IW_EV_LCP_LEN);

		/* Calculate space needed by arguments. Always allocate
		 * for max space. Easier, and won't last long... */
		extra_size = descr->max_tokens * descr->token_size;
		/* Support for very large requests */
		if((descr->flags & IW_DESCR_FLAG_NOMAX) &&
		   (wrqu_point.data.length > descr->max_tokens))
			extra_size = (wrqu_point.data.length
				      * descr->token_size);
		buffer_size = extra_size + IW_EV_POINT_LEN + IW_EV_POINT_OFF;

		/* Create the kernel buffer that we will return */
		buffer = kmalloc(buffer_size, GFP_KERNEL);
		if (buffer == NULL) {
			return -ENOMEM;
		}

		/* Put wrqu in the right place (just before extra).
		 * Leave space for IWE header and dummy pointer...
		 * Note that IW_EV_LCP_LEN==4 bytes, so it's still aligned...
		 */
		memcpy(buffer + IW_EV_LCP_LEN + IW_EV_POINT_OFF,
		       ((char *) &wrqu_point) + IW_EV_POINT_OFF,
		       IW_EV_POINT_LEN - IW_EV_LCP_LEN);
		wrqu = (union iwreq_data *) (buffer + IW_EV_LCP_LEN);

		/* Extra comes logically after that. Offset +12 bytes. */
		extra = buffer + IW_EV_POINT_OFF + IW_EV_POINT_LEN;

		/* Call the handler */
		ret = handler(dev, &info, wrqu, extra);

		/* Calculate real returned length */
		extra_size = (wrqu->data.length * descr->token_size);
		/* Re-adjust reply size */
		request->len = extra_size + IW_EV_POINT_LEN;

		/* Put the iwe header where it should, i.e. scrap the
		 * dummy pointer. */
		memcpy(buffer + IW_EV_POINT_OFF, request, IW_EV_LCP_LEN);

		/* Check if there is enough buffer up there */
		if(wrqu_point.data.length < wrqu->data.length)
			ret = -E2BIG;
	}

	/* Return the buffer to the caller */
	if (!ret) {
		*p_buf = buffer;
		*p_len = request->len;
	} else {
		/* Cleanup */
		if(buffer)
			kfree(buffer);
	}

	return ret;
}

/*
 * Wrapper to call a standard Wireless Extension SET handler.
 * We do various checks and call the handler with the proper args.
 */
static inline int rtnetlink_standard_set(struct net_device *	dev,
					 struct iw_event *	request,
					 int			request_len,
					 iw_handler		handler)
{
	const struct iw_ioctl_description *	descr = NULL;
	unsigned int				cmd;
	union iwreq_data *			wrqu;
	union iwreq_data			wrqu_point;
	int					hdr_len;
	char *					extra = NULL;
	int					extra_size = 0;
	struct iw_request_info			info;
	int					ret = -EINVAL;

	/* Get the description of the Request */
	cmd = request->cmd;
	if((cmd - SIOCIWFIRST) >= standard_ioctl_num)
		return -EOPNOTSUPP;
	descr = &(standard_ioctl[cmd - SIOCIWFIRST]);

	/* Extract fixed header from request. This is properly aligned. */
	wrqu = &request->u;

	/* Check if wrqu is complete */
	hdr_len = event_type_size[descr->header_type];
	if(request_len < hdr_len)
		return -EINVAL;

	/* Prepare the call */
	info.cmd = cmd;
	info.flags = 0;

	/* Check if we have extra data in the request or not */
	if(descr->header_type != IW_HEADER_TYPE_POINT) {

		/* No extra arguments. Trivial to handle */
		ret = handler(dev, &info, wrqu, NULL);

	} else {
		int	extra_len;

		/* Put wrqu in the right place (skip pointer) */
		memcpy(((char *) &wrqu_point) + IW_EV_POINT_OFF,
		       wrqu, IW_EV_POINT_LEN - IW_EV_LCP_LEN);
		/* Don't forget about the event code... */
		wrqu = &wrqu_point;

		/* Check if number of token fits within bounds */
		if(wrqu_point.data.length > descr->max_tokens)
			return -E2BIG;
		if(wrqu_point.data.length < descr->min_tokens)
			return -EINVAL;

		/* Real length of payload */
		extra_len = wrqu_point.data.length * descr->token_size;

		/* Check if request is self consistent */
		if((request_len - hdr_len) < extra_len)
			return -EINVAL;

		/* Always allocate for max space. Easier, and won't last
		 * long... */
		extra_size = descr->max_tokens * descr->token_size;
		extra = kmalloc(extra_size, GFP_KERNEL);
		if (extra == NULL)
			return -ENOMEM;

		/* Copy extra in aligned buffer */
		memcpy(extra, ((char *) request) + hdr_len, extra_len);

		/* Call the handler */
		ret = handler(dev, &info, &wrqu_point, extra);
	}

        /* Generate an event to notify listeners of the change */
	if ((descr->flags & IW_DESCR_FLAG_EVENT) &&
	    ((ret == 0) || (ret == -EIWCOMMIT))) {
		if(descr->flags & IW_DESCR_FLAG_RESTRICT)
			/* If the event is restricted, don't
			 * export the payload */
			wireless_send_event(dev, cmd, wrqu, NULL);
		else
			wireless_send_event(dev, cmd, wrqu, extra);
	}

	/* Cleanup - I told you it wasn't that long ;-) */
	if(extra)
		kfree(extra);

	return ret;
}

/*
 * Main RtNetlink dispatcher. Called from the main networking code
 * (do_getlink() in net/core/rtnetlink.c).
 * Check the type of Request and call the appropriate wrapper...
 */
int cfg80211_wext_nl_get(struct net_device *	dev,
			 char *			data,
			 int			len,
			 char **		p_buf,
			 int *			p_len)
{
	struct iw_event *	request = (struct iw_event *) data;
	iw_handler		handler;

	/* Check length */
	if(len < IW_EV_LCP_LEN) {
		printk(KERN_DEBUG "%s (WE.r) : RtNetlink request too short (%d)\n",
		       dev->name, len);
		return -EINVAL;
	}

	/* ReCheck length (len may have padding) */
	if(request->len > len) {
		printk(KERN_DEBUG "%s (WE.r) : RtNetlink request len invalid (%d-%d)\n",
		       dev->name, request->len, len);
		return -EINVAL;
	}

	/* Only accept GET requests in here */
	if(!IW_IS_GET(request->cmd))
		return -EOPNOTSUPP;

	/* If command is `get the encoding parameters', check if
	 * the user has the right to do it */
	if (request->cmd == SIOCGIWENCODE ||
	    request->cmd == SIOCGIWENCODEEXT) {
		if (!capable(CAP_NET_ADMIN))
			return -EPERM;
	}

	/* Special cases */
	if(request->cmd == SIOCGIWSTATS)
		/* Get Wireless Stats */
		return rtnetlink_standard_get(dev,
					      request,
					      request->len,
					      &iw_handler_get_iwstats,
					      p_buf, p_len);
	if(request->cmd == SIOCGIWPRIV)
		return -EOPNOTSUPP;

	/* Basic check */
	if (!netif_device_present(dev))
		return -ENODEV;

	/* Try to find the handler */
	handler = get_handler(dev, request->cmd);
	if (handler != NULL && request->cmd < SIOCIWFIRSTPRIV)
		return rtnetlink_standard_get(dev,
					      request,
					      request->len,
					      handler,
					      p_buf, p_len);

	return -EOPNOTSUPP;
}

/*
 * Main RtNetlink dispatcher. Called from the main networking code
 * (do_setlink() in net/core/rtnetlink.c).
 * Check the type of Request and call the appropriate wrapper...
 */
int cfg80211_wext_nl_set(struct net_device *	dev,
			 char *			data,
			 int			len)
{
	struct iw_event *	request = (struct iw_event *) data;
	iw_handler		handler;

	/* Check length */
	if(len < IW_EV_LCP_LEN) {
		printk(KERN_DEBUG "%s (WE.r) : RtNetlink request too short (%d)\n",
		       dev->name, len);
		return -EINVAL;
	}

	/* ReCheck length (len may have padding) */
	if(request->len > len) {
		printk(KERN_DEBUG "%s (WE.r) : RtNetlink request len invalid (%d-%d)\n",
		       dev->name, request->len, len);
		return -EINVAL;
	}

	/* Only accept SET requests in here */
	if(!IW_IS_SET(request->cmd))
		return -EOPNOTSUPP;

	/* Basic check */
	if (!netif_device_present(dev))
		return -ENODEV;

	/* New driver API : try to find the handler */
	handler = get_handler(dev, request->cmd);
	if(handler != NULL && request->cmd < SIOCIWFIRSTPRIV)
		return rtnetlink_standard_set(dev,
					      request,
					      request->len,
					      handler);

	return -EOPNOTSUPP;
}
#endif

/*
 * Wrapper to call a standard Wireless Extension handler.
 * We do various checks and also take care of moving data between
 * user space and kernel space.
 */
static int ioctl_standard_call(struct net_device *	dev,
			       struct ifreq *		ifr,
			       unsigned int		cmd,
			       iw_handler		handler)
{
	struct iwreq *				iwr = (struct iwreq *) ifr;
	const struct iw_ioctl_description *	descr;
	struct iw_request_info			info;
	int					ret = -EINVAL;

	/* Get the description of the IOCTL */
	if((cmd - SIOCIWFIRST) >= standard_ioctl_num)
		return -EOPNOTSUPP;
	descr = &(standard_ioctl[cmd - SIOCIWFIRST]);

	/* Prepare the call */
	info.cmd = cmd;
	info.flags = 0;

	/* Check if we have a pointer to user space data or not */
	if(descr->header_type != IW_HEADER_TYPE_POINT) {

		/* No extra arguments. Trivial to handle */
		ret = handler(dev, &info, &(iwr->u), NULL);

		/* Generate an event to notify listeners of the change */
		if((descr->flags & IW_DESCR_FLAG_EVENT) &&
		   ((ret == 0) || (ret == -EIWCOMMIT)))
			wireless_send_event(dev, cmd, &(iwr->u), NULL);
	} else {
		char *	extra;
		int	extra_size;
		int	user_length = 0;
		int	err;

		/* Calculate space needed by arguments. Always allocate
		 * for max space. Easier, and won't last long... */
		extra_size = descr->max_tokens * descr->token_size;

		/* Check what user space is giving us */
		if(IW_IS_SET(cmd)) {
			/* Check NULL pointer */
			if((iwr->u.data.pointer == NULL) &&
			   (iwr->u.data.length != 0))
				return -EFAULT;
			/* Check if number of token fits within bounds */
			if(iwr->u.data.length > descr->max_tokens)
				return -E2BIG;
			if(iwr->u.data.length < descr->min_tokens)
				return -EINVAL;
		} else {
			/* Check NULL pointer */
			if(iwr->u.data.pointer == NULL)
				return -EFAULT;
			/* Save user space buffer size for checking */
			user_length = iwr->u.data.length;

			/* Don't check if user_length > max to allow forward
			 * compatibility. The test user_length < min is
			 * implied by the test at the end. */

			/* Support for very large requests */
			if((descr->flags & IW_DESCR_FLAG_NOMAX) &&
			   (user_length > descr->max_tokens)) {
				/* Allow userspace to GET more than max so
				 * we can support any size GET requests.
				 * There is still a limit : -ENOMEM. */
				extra_size = user_length * descr->token_size;
				/* Note : user_length is originally a __u16,
				 * and token_size is controlled by us,
				 * so extra_size won't get negative and
				 * won't overflow... */
			}
		}

		/* Create the kernel buffer */
		extra = kmalloc(extra_size, GFP_KERNEL);
		if (extra == NULL) {
			return -ENOMEM;
		}

		/* If it is a SET, get all the extra data in here */
		if(IW_IS_SET(cmd) && (iwr->u.data.length != 0)) {
			err = copy_from_user(extra, iwr->u.data.pointer,
					     iwr->u.data.length *
					     descr->token_size);
			if (err) {
				kfree(extra);
				return -EFAULT;
			}
		}

		/* Call the handler */
		ret = handler(dev, &info, &(iwr->u), extra);

		/* If we have something to return to the user */
		if (!ret && IW_IS_GET(cmd)) {
			/* Check if there is enough buffer up there */
			if(user_length < iwr->u.data.length) {
				kfree(extra);
				return -E2BIG;
			}

			err = copy_to_user(iwr->u.data.pointer, extra,
					   iwr->u.data.length *
					   descr->token_size);
			if (err)
				ret =  -EFAULT;
		}

		/* Generate an event to notify listeners of the change */
		if((descr->flags & IW_DESCR_FLAG_EVENT) &&
		   ((ret == 0) || (ret == -EIWCOMMIT))) {
			if(descr->flags & IW_DESCR_FLAG_RESTRICT)
				/* If the event is restricted, don't
				 * export the payload */
				wireless_send_event(dev, cmd, &(iwr->u), NULL);
			else
				wireless_send_event(dev, cmd, &(iwr->u),
						    extra);
		}

		/* Cleanup - I told you it wasn't that long ;-) */
		kfree(extra);
	}

	return ret;
}

/* and finally the ioctl wrapper */
int cfg80211_wext_ioctl(struct ifreq *ifr, unsigned int cmd)
{
	struct net_device *dev;
	iw_handler	handler;

	/* Permissions are already checked in dev_ioctl() before calling us.
	 * The copy_to/from_user() of ifr is also dealt with in there */

	/* Make sure the device exist */
	if ((dev = __dev_get_by_name(ifr->ifr_name)) == NULL)
		return -ENODEV;

	/* A bunch of special cases, then the generic case...
	 * Note that 'cmd' is already filtered in dev_ioctl() with
	 * (cmd >= SIOCIWFIRST && cmd <= SIOCIWLAST) */
	switch(cmd) {
		case SIOCGIWSTATS:
			/* Get Wireless Stats */
			return ioctl_standard_call(dev,
						   ifr,
						   cmd,
						   &iw_handler_get_iwstats);

		case SIOCGIWPRIV:
			return -EOPNOTSUPP;
		default:
			/* Basic check */
			if (!netif_device_present(dev))
				return -ENODEV;
			handler = get_handler(dev, cmd);
			if(cmd < SIOCIWFIRSTPRIV && handler != NULL)
				return ioctl_standard_call(dev, ifr, cmd,
							   handler);
			return -EOPNOTSUPP;
	}
	return -EINVAL;
}
