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
#include <net/mac80211.h>
#include <net/cfg80211.h>
#include "ieee80211_i.h"
#include "ieee80211_rate.h"
#include "ieee80211_sysfs.h"
#include "key_sysfs.h"

static inline struct ieee80211_local *to_ieee80211_local(struct device *dev)
{
	struct wiphy *wiphy = container_of(dev, struct wiphy, dev);
	return wiphy_priv(wiphy);
}

static inline int rtnl_lock_local(struct ieee80211_local *local)
{
	rtnl_lock();
	if (unlikely(local->reg_state != IEEE80211_DEV_REGISTERED)) {
		rtnl_unlock();
		return -ENODEV;
	}
	return 0;
}

/* attributes in /sys/class/net/X/ */

static ssize_t ieee80211_if_show(struct device *d,
			struct device_attribute *attr, char *buf,
			ssize_t (*format)(const struct ieee80211_sub_if_data *,
					  char *))
{
	struct net_device *dev = to_net_dev(d);
	struct ieee80211_sub_if_data *sdata = IEEE80211_DEV_TO_SUB_IF(dev);
	ssize_t ret = -EINVAL;

	read_lock(&dev_base_lock);
	if (dev->reg_state == NETREG_REGISTERED) {
		ret = (*format)(sdata, buf);
	}
	read_unlock(&dev_base_lock);
	return ret;
}

#define IEEE80211_IF_FMT(name, field, format_string)			\
static ssize_t ieee80211_if_fmt_##name(const struct			\
			ieee80211_sub_if_data *sdata, char *buf)	\
{									\
	return sprintf(buf, format_string, sdata->field);		\
}
#define IEEE80211_IF_FMT_DEC(name, field)				\
		IEEE80211_IF_FMT(name, field, "%d\n")
#define IEEE80211_IF_FMT_HEX(name, field)				\
		IEEE80211_IF_FMT(name, field, "%#x\n")
#define IEEE80211_IF_FMT_SIZE(name, field)				\
		IEEE80211_IF_FMT(name, field, "%zd\n")

#define IEEE80211_IF_FMT_ATOMIC(name, field)				\
static ssize_t ieee80211_if_fmt_##name(const struct			\
			ieee80211_sub_if_data *sdata, char *buf)	\
{									\
	return sprintf(buf, "%d\n", atomic_read(&sdata->field));	\
}

#define IEEE80211_IF_FMT_MAC(name, field)				\
static ssize_t ieee80211_if_fmt_##name(const struct			\
			ieee80211_sub_if_data *sdata, char *buf)	\
{									\
	return sprintf(buf, MAC_FMT "\n", MAC_ARG(sdata->field));	\
}

#define __IEEE80211_IF_SHOW(name)					\
static ssize_t ieee80211_if_show_##name(struct device *d,		\
					struct device_attribute *attr,	\
					char *buf)			\
{									\
	return ieee80211_if_show(d, attr, buf, ieee80211_if_fmt_##name);\
}									\
static DEVICE_ATTR(name, S_IRUGO, ieee80211_if_show_##name, NULL);

#define IEEE80211_IF_SHOW(name, field, format)				\
		IEEE80211_IF_FMT_##format(name, field)			\
		__IEEE80211_IF_SHOW(name)

/* common attributes */
IEEE80211_IF_SHOW(channel_use, channel_use, DEC);
IEEE80211_IF_SHOW(drop_unencrypted, drop_unencrypted, DEC);
IEEE80211_IF_SHOW(eapol, eapol, DEC);
IEEE80211_IF_SHOW(ieee8021_x, ieee802_1x, DEC);

/* STA/IBSS attributes */
IEEE80211_IF_SHOW(state, u.sta.state, DEC);
IEEE80211_IF_SHOW(bssid, u.sta.bssid, MAC);
IEEE80211_IF_SHOW(prev_bssid, u.sta.prev_bssid, MAC);
IEEE80211_IF_SHOW(ssid_len, u.sta.ssid_len, SIZE);
IEEE80211_IF_SHOW(aid, u.sta.aid, DEC);
IEEE80211_IF_SHOW(ap_capab, u.sta.ap_capab, HEX);
IEEE80211_IF_SHOW(capab, u.sta.capab, HEX);
IEEE80211_IF_SHOW(extra_ie_len, u.sta.extra_ie_len, SIZE);
IEEE80211_IF_SHOW(auth_tries, u.sta.auth_tries, DEC);
IEEE80211_IF_SHOW(assoc_tries, u.sta.assoc_tries, DEC);
IEEE80211_IF_SHOW(auth_algs, u.sta.auth_algs, HEX);
IEEE80211_IF_SHOW(auth_alg, u.sta.auth_alg, DEC);
IEEE80211_IF_SHOW(auth_transaction, u.sta.auth_transaction, DEC);

static ssize_t ieee80211_if_fmt_flags(const struct
			ieee80211_sub_if_data *sdata, char *buf)
{
	return sprintf(buf, "%s%s%s%s%s%s%s\n",
		       sdata->u.sta.ssid_set ? "SSID\n" : "",
		       sdata->u.sta.bssid_set ? "BSSID\n" : "",
		       sdata->u.sta.prev_bssid_set ? "prev BSSID\n" : "",
		       sdata->u.sta.authenticated ? "AUTH\n" : "",
		       sdata->u.sta.associated ? "ASSOC\n" : "",
		       sdata->u.sta.probereq_poll ? "PROBEREQ POLL\n" : "",
		       sdata->u.sta.use_protection ? "CTS prot\n" : "");
}
__IEEE80211_IF_SHOW(flags);

/* AP attributes */
IEEE80211_IF_SHOW(num_sta_ps, u.ap.num_sta_ps, ATOMIC);
IEEE80211_IF_SHOW(dtim_period, u.ap.dtim_period, DEC);
IEEE80211_IF_SHOW(dtim_count, u.ap.dtim_count, DEC);
IEEE80211_IF_SHOW(num_beacons, u.ap.num_beacons, DEC);
IEEE80211_IF_SHOW(force_unicast_rateidx, u.ap.force_unicast_rateidx, DEC);
IEEE80211_IF_SHOW(max_ratectrl_rateidx, u.ap.max_ratectrl_rateidx, DEC);

static ssize_t ieee80211_if_fmt_num_buffered_multicast(const struct
			ieee80211_sub_if_data *sdata, char *buf)
{
	return sprintf(buf, "%u\n", skb_queue_len(&sdata->u.ap.ps_bc_buf));
}
__IEEE80211_IF_SHOW(num_buffered_multicast);

static ssize_t ieee80211_if_fmt_beacon_head_len(const struct
			ieee80211_sub_if_data *sdata, char *buf)
{
	if (sdata->u.ap.beacon_head)
		return sprintf(buf, "%d\n", sdata->u.ap.beacon_head_len);
	return sprintf(buf, "\n");
}
__IEEE80211_IF_SHOW(beacon_head_len);

static ssize_t ieee80211_if_fmt_beacon_tail_len(const struct
			ieee80211_sub_if_data *sdata, char *buf)
{
	if (sdata->u.ap.beacon_tail)
		return sprintf(buf, "%d\n", sdata->u.ap.beacon_tail_len);
	return sprintf(buf, "\n");
}
__IEEE80211_IF_SHOW(beacon_tail_len);

/* WDS attributes */
IEEE80211_IF_SHOW(peer, u.wds.remote_addr, MAC);

/* VLAN attributes */
IEEE80211_IF_SHOW(vlan_id, u.vlan.id, DEC);

/* MONITOR attributes */
static ssize_t ieee80211_if_fmt_mode(const struct
			ieee80211_sub_if_data *sdata, char *buf)
{
	struct ieee80211_local *local = sdata->local;

	return sprintf(buf, "%s\n",
		       ((local->hw.flags & IEEE80211_HW_MONITOR_DURING_OPER) ||
			local->open_count == local->monitors) ?
		       "hard" : "soft");
}
__IEEE80211_IF_SHOW(mode);

static struct attribute *ieee80211_sta_attrs[] = {
	&dev_attr_channel_use.attr,
	&dev_attr_drop_unencrypted.attr,
	&dev_attr_eapol.attr,
	&dev_attr_ieee8021_x.attr,
	&dev_attr_state.attr,
	&dev_attr_bssid.attr,
	&dev_attr_prev_bssid.attr,
	&dev_attr_ssid_len.attr,
	&dev_attr_aid.attr,
	&dev_attr_ap_capab.attr,
	&dev_attr_capab.attr,
	&dev_attr_extra_ie_len.attr,
	&dev_attr_auth_tries.attr,
	&dev_attr_assoc_tries.attr,
	&dev_attr_auth_algs.attr,
	&dev_attr_auth_alg.attr,
	&dev_attr_auth_transaction.attr,
	&dev_attr_flags.attr,
	NULL
};

static struct attribute *ieee80211_ap_attrs[] = {
	&dev_attr_channel_use.attr,
	&dev_attr_drop_unencrypted.attr,
	&dev_attr_eapol.attr,
	&dev_attr_ieee8021_x.attr,
	&dev_attr_num_sta_ps.attr,
	&dev_attr_dtim_period.attr,
	&dev_attr_dtim_count.attr,
	&dev_attr_num_beacons.attr,
	&dev_attr_force_unicast_rateidx.attr,
	&dev_attr_max_ratectrl_rateidx.attr,
	&dev_attr_num_buffered_multicast.attr,
	&dev_attr_beacon_head_len.attr,
	&dev_attr_beacon_tail_len.attr,
	NULL
};

static struct attribute *ieee80211_wds_attrs[] = {
	&dev_attr_channel_use.attr,
	&dev_attr_drop_unencrypted.attr,
	&dev_attr_eapol.attr,
	&dev_attr_ieee8021_x.attr,
	&dev_attr_peer.attr,
	NULL
};

static struct attribute *ieee80211_vlan_attrs[] = {
	&dev_attr_channel_use.attr,
	&dev_attr_drop_unencrypted.attr,
	&dev_attr_eapol.attr,
	&dev_attr_ieee8021_x.attr,
	&dev_attr_vlan_id.attr,
	NULL
};

static struct attribute *ieee80211_monitor_attrs[] = {
	&dev_attr_mode.attr,
	NULL
};

static struct attribute_group ieee80211_sta_group = {
	.name = "sta",
	.attrs = ieee80211_sta_attrs,
};

static struct attribute_group ieee80211_ap_group = {
	.name = "ap",
	.attrs = ieee80211_ap_attrs,
};

static struct attribute_group ieee80211_wds_group = {
	.name = "wds",
	.attrs = ieee80211_wds_attrs,
};

static struct attribute_group ieee80211_vlan_group = {
	.name = "vlan",
	.attrs = ieee80211_vlan_attrs,
};

static struct attribute_group ieee80211_monitor_group = {
	.name = "monitor",
	.attrs = ieee80211_monitor_attrs,
};

/* /sys/class/net/X functions */

static void __ieee80211_remove_if_group(struct kobject *kobj,
					struct ieee80211_sub_if_data *sdata)
{
	if (sdata->sysfs_group) {
		sysfs_remove_group(kobj, sdata->sysfs_group);
		sdata->sysfs_group = NULL;
	}
}

static inline void ieee80211_remove_if_group(struct kobject *kobj,
					     struct net_device *dev)
{
	__ieee80211_remove_if_group(kobj, IEEE80211_DEV_TO_SUB_IF(dev));
}

static int ieee80211_add_if_group(struct kobject *kobj,
				  struct net_device *dev)
{
	struct ieee80211_sub_if_data *sdata = IEEE80211_DEV_TO_SUB_IF(dev);
	int res = 0;

	__ieee80211_remove_if_group(kobj, sdata);
	switch (sdata->type) {
	case IEEE80211_IF_TYPE_STA:
		sdata->sysfs_group = &ieee80211_sta_group;
		break;
	case IEEE80211_IF_TYPE_AP:
		sdata->sysfs_group = &ieee80211_ap_group;
		break;
	case IEEE80211_IF_TYPE_WDS:
		sdata->sysfs_group = &ieee80211_wds_group;
		break;
	case IEEE80211_IF_TYPE_VLAN:
		sdata->sysfs_group = &ieee80211_vlan_group;
		break;
	case IEEE80211_IF_TYPE_MNTR:
		sdata->sysfs_group = &ieee80211_monitor_group;
		break;
	default:
		goto out;
	}
	res = sysfs_create_group(kobj, sdata->sysfs_group);
	if (res)
		sdata->sysfs_group = NULL;
out:
	return res;
}

int ieee80211_sysfs_change_if_type(struct net_device *dev)
{
	return ieee80211_add_if_group(&dev->dev.kobj, dev);
}

int ieee80211_sysfs_add_netdevice(struct net_device *dev)
{
	int res;

	res = ieee80211_add_if_group(&dev->dev.kobj, dev);
	if (res)
		goto err_fail_if_group;
	res = ieee80211_key_kset_sysfs_register(IEEE80211_DEV_TO_SUB_IF(dev));
	return res;

err_fail_if_group:
	return res;
}

void ieee80211_sysfs_remove_netdevice(struct net_device *dev)
{
	ieee80211_key_kset_sysfs_unregister(IEEE80211_DEV_TO_SUB_IF(dev));
	ieee80211_remove_if_group(&dev->dev.kobj, dev);
}
