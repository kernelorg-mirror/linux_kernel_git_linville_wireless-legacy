/*
 * Copyright 2003-2005	Devicescape Software, Inc.
 * Copyright (c) 2006	Jiri Benc <jbenc@suse.cz>
 * Copyright 2007	Johannes Berg <johannes@sipsolutions.net>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kobject.h>
#include <linux/sysfs.h>
#include "ieee80211_i.h"
#include "ieee80211_key.h"

/* keys attributtes */

struct key_attribute {
	struct attribute attr;
	ssize_t (*show)(const struct ieee80211_key *, char *buf);
	ssize_t (*store)(struct ieee80211_key *, const char *buf,
			 size_t count);
};

#define KEY_SHOW(name, field, format_string)				\
static ssize_t show_key_##name(const struct ieee80211_key *key, char *buf)\
{									\
	return sprintf(buf, format_string, key->field);			\
}
#define KEY_SHOW_D(name, field) KEY_SHOW(name, field, "%d\n")

#define __KEY_ATTR(name)						\
static struct key_attribute key_attr_##name =				\
	__ATTR(name, S_IRUSR, show_key_##name, NULL)

#define KEY_ATTR(name, field, format)					\
		KEY_SHOW_##format(name, field)				\
		__KEY_ATTR(name)

KEY_ATTR(length, keylen, D);
KEY_ATTR(sw_encrypt, force_sw_encrypt, D);
KEY_ATTR(index, keyidx, D);
KEY_ATTR(hw_index, hw_key_idx, D);
KEY_ATTR(tx_rx_count, tx_rx_count, D);

static ssize_t show_key_algorithm(const struct ieee80211_key *key, char *buf)
{
	char *alg;

	switch (key->alg) {
	case ALG_WEP:
		alg = "WEP";
		break;
	case ALG_TKIP:
		alg = "TKIP";
		break;
	case ALG_CCMP:
		alg = "CCMP";
		break;
	default:
		return 0;
	}
	return sprintf(buf, "%s\n", alg);
}
__KEY_ATTR(algorithm);

static ssize_t show_key_tx_spec(const struct ieee80211_key *key, char *buf)
{
	const u8 *tpn;

	switch (key->alg) {
	case ALG_WEP:
		return sprintf(buf, "\n");
	case ALG_TKIP:
		return sprintf(buf, "%08x %04x\n", key->u.tkip.iv32,
			       key->u.tkip.iv16);
	case ALG_CCMP:
		tpn = key->u.ccmp.tx_pn;
		return sprintf(buf, "%02x%02x%02x%02x%02x%02x\n", tpn[0],
			       tpn[1], tpn[2], tpn[3], tpn[4], tpn[5]);
	default:
		return 0;
	}
}
__KEY_ATTR(tx_spec);

static ssize_t show_key_rx_spec(const struct ieee80211_key *key, char *buf)
{
	int i;
	const u8 *rpn;
	char *p = buf;

	switch (key->alg) {
	case ALG_WEP:
		return sprintf(buf, "\n");
	case ALG_TKIP:
		for (i = 0; i < NUM_RX_DATA_QUEUES; i++)
			p += sprintf(p, "%08x %04x\n",
				     key->u.tkip.iv32_rx[i],
				     key->u.tkip.iv16_rx[i]);
		return (p - buf);
	case ALG_CCMP:
		for (i = 0; i < NUM_RX_DATA_QUEUES; i++) {
			rpn = key->u.ccmp.rx_pn[i];
			p += sprintf(p, "%02x%02x%02x%02x%02x%02x\n", rpn[0],
				     rpn[1], rpn[2], rpn[3], rpn[4], rpn[5]);
		}
		return (p - buf);
	default:
		return 0;
	}
}
__KEY_ATTR(rx_spec);

static ssize_t show_key_replays(const struct ieee80211_key *key, char *buf)
{
	if (key->alg != ALG_CCMP)
		return 0;
	return sprintf(buf, "%u\n", key->u.ccmp.replays);
}
__KEY_ATTR(replays);

static ssize_t show_key_key(const struct ieee80211_key *key, char *buf)
{
	int i;
	char *p = buf;

	for (i = 0; i < key->keylen; i++)
		p += sprintf(p, "%02x", key->key[i]);
	p += sprintf(p, "\n");
	return (p - buf);
}
__KEY_ATTR(key);

static struct attribute *key_ktype_attrs[] = {
	&key_attr_length.attr,
	&key_attr_sw_encrypt.attr,
	&key_attr_index.attr,
	&key_attr_hw_index.attr,
	&key_attr_tx_rx_count.attr,
	&key_attr_algorithm.attr,
	&key_attr_tx_spec.attr,
	&key_attr_rx_spec.attr,
	&key_attr_replays.attr,
	&key_attr_key.attr,
	NULL
};

/* structures and functions */

static ssize_t key_sysfs_show(struct kobject *kobj, struct attribute *attr,
			      char *buf)
{
	struct key_attribute *key_attr;
	struct ieee80211_key *key;

	key_attr = container_of(attr, struct key_attribute, attr);
	key = container_of(kobj, struct ieee80211_key, kobj);
	return key_attr->show(key, buf);
}

static struct sysfs_ops key_ktype_ops = {
	.show = key_sysfs_show,
};

static struct kobj_type key_ktype = {
	.release = ieee80211_key_release,
	.sysfs_ops = &key_ktype_ops,
	.default_attrs = key_ktype_attrs,
};

int ieee80211_key_kset_sysfs_register(struct ieee80211_sub_if_data *sdata)
{
	int res;

	res = kobject_set_name(&sdata->key_kset.kobj, "keys");
	if (res)
		return res;
	sdata->key_kset.kobj.parent = &sdata->dev->dev.kobj;
	sdata->key_kset.ktype = &key_ktype;
	return kset_register(&sdata->key_kset);
}

void ieee80211_key_kset_sysfs_unregister(struct ieee80211_sub_if_data *sdata)
{
	kset_unregister(&sdata->key_kset);
}

void ieee80211_key_sysfs_set_kset(struct ieee80211_key *key, struct kset *kset)
{
	key->kobj.kset = kset;
	if (!kset)
		key->kobj.ktype = &key_ktype;
}

int ieee80211_key_sysfs_add(struct ieee80211_key *key)
{
	return kobject_add(&key->kobj);
}

void ieee80211_key_sysfs_remove(struct ieee80211_key *key)
{
	if (key)
		kobject_del(&key->kobj);
}

int ieee80211_key_sysfs_add_default(struct ieee80211_sub_if_data *sdata)
{
	return sysfs_create_link(&sdata->key_kset.kobj,
				 &sdata->default_key->kobj, "default");
}

void ieee80211_key_sysfs_remove_default(struct ieee80211_sub_if_data *sdata)
{
	if (sdata->default_key)
		sysfs_remove_link(&sdata->key_kset.kobj, "default");
}
