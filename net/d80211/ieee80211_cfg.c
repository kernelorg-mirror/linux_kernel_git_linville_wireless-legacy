/*
 * d80211 configuration hooks for cfg80211
 *
 * Copyright 2006	Johannes Berg <johannes@sipsolutions.net>
 *
 * This file is GPLv2 as found in COPYING.
 */

#include <net/cfg80211.h>
#include "ieee80211_i.h"
#include "ieee80211_cfg.h"

static int ieee80211_list_interfaces(struct wiphy *wiphy, void *data,
				     int (*one)(void *data, int ifindex))
{
	struct ieee80211_local *local = wiphy_priv(wiphy);
	struct ieee80211_sub_if_data *subif;
	int err = 0;

	spin_lock_bh(&local->sub_if_lock);
	list_for_each_entry(subif, &local->sub_if_list, list) {
		err = one(data, subif->dev->ifindex);
		if (err)
			break;
	}
	spin_unlock_bh(&local->sub_if_lock);
	return err;
}

struct cfg80211_ops d80211_config_ops = {
	.list_interfaces = ieee80211_list_interfaces,
};
