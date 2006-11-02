/*
 * some foo for wext compat/wext interoperability
 */
#ifndef _WEXT_H
#define _WEXT_H
#include <linux/wireless.h>
extern struct iw_statistics *get_wireless_stats(struct net_device *dev,
						struct iw_statistics *out);
extern const struct iw_ioctl_description standard_ioctl[];
extern const unsigned standard_ioctl_num;
extern const struct iw_ioctl_description standard_event[];
extern const int event_type_size[];
#endif /* _WEXT_H */
