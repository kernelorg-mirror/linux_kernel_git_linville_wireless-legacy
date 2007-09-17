obj-$(CONFIG_ZD1211RW_MAC80211) += zd1211rw-mac80211.o

zd1211rw-mac80211-objs := zd_chip.o zd_mac.o \
		zd_rf_al2230.o zd_rf_rf2959.o \
		zd_rf_al7230b.o zd_rf_uw2453.o \
		zd_ieee80211.o zd_rf.o zd_usb.o zd_util.o

ifeq ($(CONFIG_ZD1211RW_MAC80211_DEBUG),y)
EXTRA_CFLAGS += -DDEBUG
endif

