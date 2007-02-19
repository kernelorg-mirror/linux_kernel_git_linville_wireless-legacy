/*
 * things we only need in cfg80211 when it is modular.
 *
 * Copyright 2007       Johannes Berg <johannes@sipsolutions.net>
 */

#include "wext.h"

int cfg80211_wext_init(void)
{
	cfg80211_ioctl_ops.do_wext_ioctl = cfg80211_wext_ioctl;
	cfg80211_ioctl_ops.module = THIS_MODULE;
	return 0;
}

void cfg80211_wext_exit(void)
{
	cfg80211_ioctl_ops.module = NULL;
	cfg80211_ioctl_ops.do_wext_ioctl = NULL;
}
