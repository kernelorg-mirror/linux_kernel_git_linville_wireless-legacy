obj-$(CONFIG_CFG80211) += cfg80211.o

cfg80211-objs := \
	core.o nl80211.o

obj-$(CONFIG_WIRELESS_EXT) += wext-old.o

obj-nn :=
obj-yy :=
obj-yn :=
obj-ny :=

# this needs to be compiled in...
obj-$(CONFIG_CFG80211_WEXT_COMPAT) += wext-compat.o
obj-$(CONFIG_CFG80211_WEXTNL_COMPAT)$(CONFIG_NET_WIRELESS_RTNETLINK) += wext-common.o
obj-y += $(obj-yy) $(obj-yn) $(obj-ny)
