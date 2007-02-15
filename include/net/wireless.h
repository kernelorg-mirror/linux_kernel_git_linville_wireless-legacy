#ifndef __NET_WIRELESS_H
#define __NET_WIRELESS_H

/*
 * internal definitions for wireless
 */

#if defined(CONFIG_CFG80211_WEXT_COMPAT) || defined(CONFIG_WIRELESS_EXT)
int wext_ioctl(unsigned int cmd, struct ifreq *ifreq, void __user *arg);
int wireless_proc_init(void);
#else
static inline
int wext_ioctl(unsigned int cmd, struct ifreq *ifreq, void __user *arg)
{
	return -EINVAL;
}
static inline int wireless_proc_init(void)
{
	return 0;
}
#endif

#endif /* __NET_WIRELESS_H */
