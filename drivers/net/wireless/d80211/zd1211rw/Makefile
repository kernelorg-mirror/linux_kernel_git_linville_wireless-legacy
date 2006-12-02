obj-$(CONFIG_ZD1211RW_D80211) += zd1211rw-d80211.o

zd1211rw-d80211-objs := zd_chip.o zd_ieee80211.o \
		zd_mac.o zd_netdev.o \
		zd_rf_al2230.o zd_rf_rf2959.o \
		zd_rf_al7230b.o \
		zd_rf.o zd_usb.o zd_util.o

ifeq ($(CONFIG_ZD1211RW_D80211_DEBUG),y)
EXTRA_CFLAGS += -DDEBUG
endif

