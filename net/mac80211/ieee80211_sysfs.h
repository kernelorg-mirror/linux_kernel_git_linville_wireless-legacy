/* routines exported for sysfs handling */

#ifndef __IEEE80211_SYSFS_H
#define __IEEE80211_SYSFS_H

int ieee80211_sysfs_add_netdevice(struct net_device *dev);
void ieee80211_sysfs_remove_netdevice(struct net_device *dev);
int ieee80211_sysfs_change_if_type(struct net_device *dev);

#endif /* __IEEE80211_SYSFS_H */
