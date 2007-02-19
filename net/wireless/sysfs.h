#ifndef __WIRELESS_SYSFS_H
#define __WIRELESS_SYSFS_H

extern int wiphy_sysfs_init(void);
extern void wiphy_sysfs_exit(void);

extern int wiphy_sysfs_add(struct wiphy *wiphy);
extern void wiphy_sysfs_del(struct wiphy *wiphy);

#endif /* __WIRELESS_SYSFS_H */
