#ifndef __MAC80211_KEY_SYSFS_H
#define __MAC80211_KEY_SYSFS_H

int ieee80211_key_kset_sysfs_register(struct ieee80211_sub_if_data *sdata);
void ieee80211_key_kset_sysfs_unregister(struct ieee80211_sub_if_data *sdata);
void ieee80211_key_sysfs_set_kset(struct ieee80211_key *key, struct kset *kset);
int ieee80211_key_sysfs_add(struct ieee80211_key *key);
void ieee80211_key_sysfs_remove(struct ieee80211_key *key);
int ieee80211_key_sysfs_add_default(struct ieee80211_sub_if_data *sdata);
void ieee80211_key_sysfs_remove_default(struct ieee80211_sub_if_data *sdata);

#endif /* __MAC80211_KEY_SYSFS_H */
