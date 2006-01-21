/*
 * IEEE 802.11 driver (80211.o) -- Linux 2.4/2.6 compatibility code
 * Copyright 2003, Instant802 Networks, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IEEE80211_COMPAT_H
#define IEEE80211_COMPAT_H

#define NEW_MODULE_CODE

#define TASK_QUEUE struct work_struct

#define TASK_SCHEDULE(q) schedule_work(q);

#define TASK_FLUSH_SCHEDULED() flush_scheduled_work()

static inline void TASK_QUEUE_INIT(struct work_struct *wq,
				     void (*routine)(void *), void *data)
{
	INIT_WORK(wq, routine, data);
}

#endif /* IEEE80211_COMPAT_H */
