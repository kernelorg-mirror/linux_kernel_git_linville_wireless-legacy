/*

  Broadcom BCM43xx wireless driver

  Copyright (c) 2005 Martin Langer <martin-langer@gmx.de>
  Copyright (c) 2005 Stefano Brivio <st3@riseup.net>
  Copyright (c) 2005, 2006 Michael Buesch <mbuesch@freenet.de>
  Copyright (c) 2005 Danny van Dyk <kugelfang@gentoo.org>
  Copyright (c) 2005 Andreas Jaggi <andreas.jaggi@waterwave.ch>

  Some parts of the code in this file are derived from the ipw2200
  driver  Copyright(c) 2003 - 2004 Intel Corporation.

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; see the file COPYING.  If not, write to
  the Free Software Foundation, Inc., 51 Franklin Steet, Fifth Floor,
  Boston, MA 02110-1301, USA.

*/

#include <linux/delay.h>
#include <linux/init.h>
#include <linux/moduleparam.h>
#include <linux/if_arp.h>
#include <linux/etherdevice.h>
#include <linux/version.h>
#include <linux/firmware.h>
#include <linux/wireless.h>
#include <linux/workqueue.h>
#include <linux/skbuff.h>
#include <linux/dma-mapping.h>
#include <net/iw_handler.h>

#include "bcm43xx.h"
#include "bcm43xx_main.h"
#include "bcm43xx_debugfs.h"
#include "bcm43xx_phy.h"
#include "bcm43xx_dma.h"
#include "bcm43xx_pio.h"
#include "bcm43xx_power.h"
#include "bcm43xx_sysfs.h"
#include "bcm43xx_ethtool.h"
#include "bcm43xx_xmit.h"
#include "bcm43xx_sysfs.h"
#include "bcm43xx_lo.h"


MODULE_DESCRIPTION("Broadcom BCM43xx wireless driver");
MODULE_AUTHOR("Martin Langer");
MODULE_AUTHOR("Stefano Brivio");
MODULE_AUTHOR("Michael Buesch");
MODULE_LICENSE("GPL");


extern char *nvram_get(char *name);


#if defined(CONFIG_BCM43XX_D80211_DMA) && defined(CONFIG_BCM43XX_D80211_PIO)
static int modparam_pio;
module_param_named(pio, modparam_pio, int, 0444);
MODULE_PARM_DESC(pio, "enable(1) / disable(0) PIO mode");
#elif defined(CONFIG_BCM43XX_D80211_DMA)
# define modparam_pio	0
#elif defined(CONFIG_BCM43XX_D80211_PIO)
# define modparam_pio	1
#endif

static int modparam_bad_frames_preempt;
module_param_named(bad_frames_preempt, modparam_bad_frames_preempt, int, 0444);
MODULE_PARM_DESC(bad_frames_preempt, "enable(1) / disable(0) Bad Frames Preemption");

static int modparam_short_retry = BCM43xx_DEFAULT_SHORT_RETRY_LIMIT;
module_param_named(short_retry, modparam_short_retry, int, 0444);
MODULE_PARM_DESC(short_retry, "Short-Retry-Limit (0 - 15)");

static int modparam_long_retry = BCM43xx_DEFAULT_LONG_RETRY_LIMIT;
module_param_named(long_retry, modparam_long_retry, int, 0444);
MODULE_PARM_DESC(long_retry, "Long-Retry-Limit (0 - 15)");

static int modparam_noleds;
module_param_named(noleds, modparam_noleds, int, 0444);
MODULE_PARM_DESC(noleds, "Turn off all LED activity");

static char modparam_fwpostfix[16];
module_param_string(fwpostfix, modparam_fwpostfix, 16, 0444);
MODULE_PARM_DESC(fwpostfix, "Postfix for the .fw files to load.");


/* If you want to debug with just a single device, enable this,
 * where the string is the pci device ID (as given by the kernel's
 * pci_name function) of the device to be used.
 */
//#define DEBUG_SINGLE_DEVICE_ONLY	"0001:11:00.0"

/* If you want to enable printing of each MMIO access, enable this. */
//#define DEBUG_ENABLE_MMIO_PRINT

/* If you want to enable printing of MMIO access within
 * ucode/pcm upload, initvals write, enable this.
 */
//#define DEBUG_ENABLE_UCODE_MMIO_PRINT

/* If you want to enable printing of PCI Config Space access, enable this */
//#define DEBUG_ENABLE_PCILOG


static int bcm43xx_net_stop(struct net_device *net_dev);
static int bcm43xx_net_open(struct net_device *net_dev);

/* Detailed list maintained at:
 * http://openfacts.berlios.de/index-en.phtml?title=Bcm43xxDevices
 */
static struct pci_device_id bcm43xx_pci_tbl[] = {
	/* Broadcom 4303 802.11b */
	{ PCI_VENDOR_ID_BROADCOM, 0x4301, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4307 802.11b */
	{ PCI_VENDOR_ID_BROADCOM, 0x4307, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4311 802.11a/b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4311, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4312 802.11a/b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4312, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4318 802.11b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4318, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4319 802.11b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4319, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4306 802.11b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4320, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4306 802.11a */
//	{ PCI_VENDOR_ID_BROADCOM, 0x4321, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 4309 802.11a/b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4324, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	/* Broadcom 43XG 802.11b/g */
	{ PCI_VENDOR_ID_BROADCOM, 0x4325, PCI_ANY_ID, PCI_ANY_ID, 0, 0, 0 },
	{ 0 },
};
MODULE_DEVICE_TABLE(pci, bcm43xx_pci_tbl);


#define RATETAB_ENT(_rateid, _flags) \
	{						\
		.rate	= (((_rateid) * 10) / 2),	\
		.val	= (_rateid),			\
		.val2	= (_rateid),			\
		.flags	= (_flags),			\
	}
static const struct ieee80211_rate bcm43xx_cck_ratetable[] = {
	RATETAB_ENT(BCM43xx_CCK_RATE_1MB, IEEE80211_RATE_CCK),
	RATETAB_ENT(BCM43xx_CCK_RATE_2MB, IEEE80211_RATE_CCK_2),
	RATETAB_ENT(BCM43xx_CCK_RATE_5MB, IEEE80211_RATE_CCK_2),
	RATETAB_ENT(BCM43xx_CCK_RATE_11MB, IEEE80211_RATE_CCK_2),
};
static const struct ieee80211_rate bcm43xx_ofdm_ratetable[] = {
	RATETAB_ENT(BCM43xx_OFDM_RATE_6MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_9MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_12MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_18MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_24MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_36MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_48MB, IEEE80211_RATE_OFDM),
	RATETAB_ENT(BCM43xx_OFDM_RATE_54MB, IEEE80211_RATE_OFDM),
};
#define CHANTAB_ENT(_chanid, _freq) \
	{							\
		.chan	= (_chanid),				\
		.freq	= (_freq),				\
		.val	= (_chanid),				\
		.flag	= IEEE80211_CHAN_W_SCAN |		\
			  IEEE80211_CHAN_W_ACTIVE_SCAN |	\
			  IEEE80211_CHAN_W_IBSS,		\
		.power_level	= 0xFF,				\
		.antenna_max	= 0xFF,				\
	}
static const struct ieee80211_channel bcm43xx_bg_chantable[] = {
	CHANTAB_ENT(1, 2412),
	CHANTAB_ENT(2, 2417),
	CHANTAB_ENT(3, 2422),
	CHANTAB_ENT(4, 2427),
	CHANTAB_ENT(5, 2432),
	CHANTAB_ENT(6, 2437),
	CHANTAB_ENT(7, 2442),
	CHANTAB_ENT(8, 2447),
	CHANTAB_ENT(9, 2452),
	CHANTAB_ENT(10, 2457),
	CHANTAB_ENT(11, 2462),
	CHANTAB_ENT(12, 2467),
	CHANTAB_ENT(13, 2472),
	CHANTAB_ENT(14, 2484),
};
static const struct ieee80211_channel bcm43xx_a_chantable[] = {
	CHANTAB_ENT(36, 5180),
	CHANTAB_ENT(40, 5200),
	CHANTAB_ENT(44, 5220),
	CHANTAB_ENT(48, 5240),
	CHANTAB_ENT(52, 5260),
	CHANTAB_ENT(56, 5280),
	CHANTAB_ENT(60, 5300),
	CHANTAB_ENT(64, 5320),
	CHANTAB_ENT(149, 5745),
	CHANTAB_ENT(153, 5765),
	CHANTAB_ENT(157, 5785),
	CHANTAB_ENT(161, 5805),
	CHANTAB_ENT(165, 5825),
};


static void bcm43xx_ram_write(struct bcm43xx_private *bcm, u16 offset, u32 val)
{
	u32 status;

	assert(offset % 4 == 0);

	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	if (status & BCM43xx_SBF_XFER_REG_BYTESWAP)
		val = swab32(val);

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_RAM_CONTROL, offset);
	mmiowb();
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_RAM_DATA, val);
}

static inline
void bcm43xx_shm_control_word(struct bcm43xx_private *bcm,
			      u16 routing, u16 offset)
{
	u32 control;

	/* "offset" is the WORD offset. */

	control = routing;
	control <<= 16;
	control |= offset;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_SHM_CONTROL, control);
}

u32 bcm43xx_shm_read32(struct bcm43xx_private *bcm,
		       u16 routing, u16 offset)
{
	u32 ret;

	if (routing == BCM43xx_SHM_SHARED) {
		if (offset & 0x0003) {
			/* Unaligned access */
			bcm43xx_shm_control_word(bcm, routing, offset >> 2);
			ret = bcm43xx_read16(bcm->wlcore,
					     BCM43xx_MMIO_SHM_DATA_UNALIGNED);
			ret <<= 16;
			bcm43xx_shm_control_word(bcm, routing, (offset >> 2) + 1);
			ret |= bcm43xx_read16(bcm->wlcore,
					      BCM43xx_MMIO_SHM_DATA);

			return ret;
		}
		offset >>= 2;
	}
	bcm43xx_shm_control_word(bcm, routing, offset);
	ret = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_SHM_DATA);

	return ret;
}

u16 bcm43xx_shm_read16(struct bcm43xx_private *bcm,
		       u16 routing, u16 offset)
{
	u16 ret;

	if (routing == BCM43xx_SHM_SHARED) {
		if (offset & 0x0003) {
			/* Unaligned access */
			bcm43xx_shm_control_word(bcm, routing, offset >> 2);
			ret = bcm43xx_read16(bcm->wlcore,
					     BCM43xx_MMIO_SHM_DATA_UNALIGNED);

			return ret;
		}
		offset >>= 2;
	}
	bcm43xx_shm_control_word(bcm, routing, offset);
	ret = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_SHM_DATA);

	return ret;
}

void bcm43xx_shm_write32(struct bcm43xx_private *bcm,
			 u16 routing, u16 offset,
			 u32 value)
{
	if (routing == BCM43xx_SHM_SHARED) {
		if (offset & 0x0003) {
			/* Unaligned access */
			bcm43xx_shm_control_word(bcm, routing, offset >> 2);
			mmiowb();
			bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_SHM_DATA_UNALIGNED,
					(value >> 16) & 0xffff);
			mmiowb();
			bcm43xx_shm_control_word(bcm, routing, (offset >> 2) + 1);
			mmiowb();
			bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_SHM_DATA,
					value & 0xffff);
			return;
		}
		offset >>= 2;
	}
	bcm43xx_shm_control_word(bcm, routing, offset);
	mmiowb();
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_SHM_DATA, value);
}

void bcm43xx_shm_write16(struct bcm43xx_private *bcm,
			 u16 routing, u16 offset,
			 u16 value)
{
	if (routing == BCM43xx_SHM_SHARED) {
		if (offset & 0x0003) {
			/* Unaligned access */
			bcm43xx_shm_control_word(bcm, routing, offset >> 2);
			mmiowb();
			bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_SHM_DATA_UNALIGNED,
					value);
			return;
		}
		offset >>= 2;
	}
	bcm43xx_shm_control_word(bcm, routing, offset);
	mmiowb();
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_SHM_DATA, value);
}

/* Read HostFlags */
u32 bcm43xx_hf_read(struct bcm43xx_private *bcm)
{
	u32 ret;

	ret = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				 BCM43xx_SHM_SH_HOSTFHI);
	ret <<= 16;
	ret |= bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				  BCM43xx_SHM_SH_HOSTFLO);

	return ret;
}

/* Write HostFlags */
void bcm43xx_hf_write(struct bcm43xx_private *bcm, u32 value)
{
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_HOSTFLO,
			    (value & 0x0000FFFF));
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_HOSTFHI,
			    ((value & 0xFFFF0000) >> 16));
}

void bcm43xx_tsf_read(struct bcm43xx_private *bcm, u64 *tsf)
{
	/* We need to be careful. As we read the TSF from multiple
	 * registers, we should take care of register overflows.
	 * In theory, the whole tsf read process should be atomic.
	 * We try to be atomic here, by restaring the read process,
	 * if any of the high registers changed (overflew).
	 */
	if (bcm->wlcore->rev >= 3) {
		u32 low, high, high2;

		do {
			high = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_HIGH);
			low = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_LOW);
			high2 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_HIGH);
		} while (unlikely(high != high2));

		*tsf = high;
		*tsf <<= 32;
		*tsf |= low;
	} else {
		u64 tmp;
		u16 v0, v1, v2, v3;
		u16 test1, test2, test3;

		do {
			v3 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_3);
			v2 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_2);
			v1 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_1);
			v0 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_0);

			test3 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_3);
			test2 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_2);
			test1 = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_TSF_1);
		} while (v3 != test3 || v2 != test2 || v1 != test1);

		*tsf = v3;
		*tsf <<= 48;
		tmp = v2;
		tmp <<= 32;
		*tsf |= tmp;
		tmp = v1;
		tmp <<= 16;
		*tsf |= tmp;
		*tsf |= v0;
	}
}

static void bcm43xx_time_lock(struct bcm43xx_private *bcm)
{
	u32 status;

	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	status |= BCM43xx_SBF_TIME_UPDATE;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, status);
	mmiowb();
}

static void bcm43xx_time_unlock(struct bcm43xx_private *bcm)
{
	u32 status;

	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	status &= ~BCM43xx_SBF_TIME_UPDATE;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, status);
}

static void bcm43xx_tsf_write_locked(struct bcm43xx_private *bcm, u64 tsf)
{
	/* Be careful with the in-progress timer.
	 * First zero out the low register, so we have a full
	 * register-overflow duration to complete the operation.
	 */
	if (bcm->wlcore->rev >= 3) {
		u32 lo = (tsf & 0x00000000FFFFFFFFULL);
		u32 hi = (tsf & 0xFFFFFFFF00000000ULL) >> 32;

		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_LOW, 0);
		mmiowb();
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_HIGH, hi);
		mmiowb();
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_REV3PLUS_TSF_LOW, lo);
	} else {
		u16 v0 = (tsf & 0x000000000000FFFFULL);
		u16 v1 = (tsf & 0x00000000FFFF0000ULL) >> 16;
		u16 v2 = (tsf & 0x0000FFFF00000000ULL) >> 32;
		u16 v3 = (tsf & 0xFFFF000000000000ULL) >> 48;

		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_TSF_0, 0);
		mmiowb();
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_TSF_3, v3);
		mmiowb();
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_TSF_2, v2);
		mmiowb();
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_TSF_1, v1);
		mmiowb();
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_TSF_0, v0);
	}
}

void bcm43xx_tsf_write(struct bcm43xx_private *bcm, u64 tsf)
{
	bcm43xx_time_lock(bcm);
	bcm43xx_tsf_write_locked(bcm, tsf);
	bcm43xx_time_unlock(bcm);
}

static void bcm43xx_measure_channel_change_time(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy;
	u64 start, stop;
	unsigned long flags;
	u8 oldchan, testchan;

	/* We (ab)use the bcm43xx TSF timer to measure the time needed
	 * to switch channels. This information is handed over to
	 * the ieee80211 subsystem.
	 * Time is measured in microseconds.
	 */

	spin_lock_irqsave(&bcm->irq_lock, flags);
	phy = bcm43xx_current_phy(bcm);
	oldchan = phy->channel;
	testchan = (oldchan == 6) ? 7 : 6;
	bcm43xx_tsf_read(bcm, &start);
	bcm43xx_radio_selectchannel(bcm, testchan, 0);
	bcm43xx_tsf_read(bcm, &stop);
	bcm43xx_radio_selectchannel(bcm, oldchan, 0);
	spin_unlock_irqrestore(&bcm->irq_lock, flags);

	assert(stop > start);
	bcm->ieee->channel_change_time = stop - start;
}

static
void bcm43xx_macfilter_set(struct bcm43xx_private *bcm,
			   u16 offset,
			   const u8 *mac)
{
	u16 data;

	offset |= 0x0020;
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_MACFILTER_CONTROL, offset);

	data = mac[0];
	data |= mac[1] << 8;
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_MACFILTER_DATA, data);
	data = mac[2];
	data |= mac[3] << 8;
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_MACFILTER_DATA, data);
	data = mac[4];
	data |= mac[5] << 8;
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_MACFILTER_DATA, data);
}

static void bcm43xx_macfilter_clear(struct bcm43xx_private *bcm,
				    u16 offset)
{
	static const u8 zero_addr[ETH_ALEN] = { 0 };

	bcm43xx_macfilter_set(bcm, offset, zero_addr);
}

static void bcm43xx_write_mac_bssid_templates(struct bcm43xx_private *bcm)
{
	static const u8 zero_addr[ETH_ALEN] = { 0 };
	const u8 *mac;
	const u8 *bssid;
	u8 mac_bssid[ETH_ALEN * 2];
	int i;
	u32 tmp;

	bssid = bcm->interface.bssid;
	if (!bssid)
		bssid = zero_addr;
	mac = bcm->interface.mac_addr;
	if (!mac)
		mac = zero_addr;

	memcpy(mac_bssid, mac, ETH_ALEN);
	memcpy(mac_bssid + ETH_ALEN, bssid, ETH_ALEN);

	/* Write our MAC address and BSSID to template ram */
	for (i = 0; i < ARRAY_SIZE(mac_bssid); i += sizeof(u32)) {
		tmp =  (u32)(mac_bssid[i + 0]);
		tmp |= (u32)(mac_bssid[i + 1]) << 8;
		tmp |= (u32)(mac_bssid[i + 2]) << 16;
		tmp |= (u32)(mac_bssid[i + 3]) << 24;
		bcm43xx_ram_write(bcm, 0x20 + i, tmp);
	}
}

static void bcm43xx_set_slot_time(struct bcm43xx_private *bcm, u16 slot_time)
{
	/* slot_time is in usec. */
	if (bcm43xx_current_phy(bcm)->type != BCM43xx_PHYTYPE_G)
		return;
	bcm43xx_write16(bcm->wlcore, 0x684, 510 + slot_time);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0010, slot_time);
}

static void bcm43xx_short_slot_timing_enable(struct bcm43xx_private *bcm)
{
	bcm43xx_set_slot_time(bcm, 9);
	bcm->short_slot = 1;
}

static void bcm43xx_short_slot_timing_disable(struct bcm43xx_private *bcm)
{
	bcm43xx_set_slot_time(bcm, 20);
	bcm->short_slot = 0;
}

/* Enable a Generic IRQ. "mask" is the mask of which IRQs to enable.
 * Returns the _previously_ enabled IRQ mask.
 */
static inline u32 bcm43xx_interrupt_enable(struct ssb_core *core, u32 mask)
{
	u32 old_mask;

	old_mask = bcm43xx_read32(core, BCM43xx_MMIO_GEN_IRQ_MASK);
	bcm43xx_write32(core, BCM43xx_MMIO_GEN_IRQ_MASK, old_mask | mask);

	return old_mask;
}

/* Disable a Generic IRQ. "mask" is the mask of which IRQs to disable.
 * Returns the _previously_ enabled IRQ mask.
 */
static inline u32 bcm43xx_interrupt_disable(struct ssb_core *core, u32 mask)
{
	u32 old_mask;

	old_mask = bcm43xx_read32(core, BCM43xx_MMIO_GEN_IRQ_MASK);
	bcm43xx_write32(core, BCM43xx_MMIO_GEN_IRQ_MASK, old_mask & ~mask);

	return old_mask;
}

/* Synchronize IRQ top- and bottom-half.
 * IRQs must be masked before calling this.
 * This must not be called with the irq_lock held.
 */
static void bcm43xx_synchronize_irq(struct bcm43xx_private *bcm)
{
	synchronize_irq(bcm->irq);
	tasklet_disable(&bcm->isr_tasklet);
}

/* Make sure we don't receive more data from the device. */
static int bcm43xx_disable_interrupts_sync(struct bcm43xx_private *bcm)
{
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (unlikely(bcm43xx_status(bcm) != BCM43xx_STAT_INITIALIZED)) {
		spin_unlock_irqrestore(&bcm->irq_lock, flags);
		return -EBUSY;
	}
	bcm43xx_interrupt_disable(bcm->wlcore, BCM43xx_IRQ_ALL);
	bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_MASK); /* flush */
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	bcm43xx_synchronize_irq(bcm);

	return 0;
}

static int bcm43xx_read_radioinfo(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	u32 radio_id;
	u16 manufact;
	u16 version;
	u8 revision;

	if (bcm->ssb.chip_id == 0x4317) {
		if (bcm->ssb.chip_rev == 0x00)
			radio_id = 0x3205017F;
		else if (bcm->ssb.chip_rev == 0x01)
			radio_id = 0x4205017F;
		else
			radio_id = 0x5205017F;
	} else {
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_RADIO_CONTROL,
				BCM43xx_RADIOCTL_ID);
		radio_id = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_RADIO_DATA_HIGH);
		radio_id <<= 16;
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_RADIO_CONTROL,
				BCM43xx_RADIOCTL_ID);
		radio_id |= bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_RADIO_DATA_LOW);
	}

	manufact = (radio_id & 0x00000FFF);
	version = (radio_id & 0x0FFFF000) >> 12;
	revision = (radio_id & 0xF0000000) >> 28;

	dprintk(KERN_INFO PFX "Detected Radio: ID: %x (Manuf: %x Ver: %x Rev: %x)\n",
		radio_id, manufact, version, revision);

	switch (phy->type) {
	case BCM43xx_PHYTYPE_A:
		if ((version != 0x2060) || (revision != 1) || (manufact != 0x17f))
			goto err_unsupported_radio;
		break;
	case BCM43xx_PHYTYPE_B:
		if ((version & 0xFFF0) != 0x2050)
			goto err_unsupported_radio;
		break;
	case BCM43xx_PHYTYPE_G:
		if (version != 0x2050)
			goto err_unsupported_radio;
		break;
	}

	phy->radio_manuf = manufact;
	phy->radio_ver = version;
	phy->radio_rev = revision;

	return 0;

err_unsupported_radio:
	printk(KERN_ERR PFX "Unsupported Radio connected to the PHY!\n");
	return -ENODEV;
}

#ifdef CONFIG_BCM947XX
static void bcm43xx_aton(const char *str, u8 *dest)
{
	int i = 0;

	for (;;) {
		dest[i++] = (char)simple_strtoul(str, NULL, 16);
		str += 2;
		if (!*str++ || i == 6)
			break;
	}
}
#endif

static int bcm43xx_sprom_extract(struct bcm43xx_private *bcm)
{
	int err = 0;

#ifdef CONFIG_BCM947XX
	char *c;

	/* Can't read the SPROM on this embedded device.
	 * (This would result in a bus error). Data is
	 * stored in nvram instead.
	 */
        c = nvram_get("boardflags");
	if (c)
		bcm->sprom.r1.boardflags_lo = simple_strtoul(c, NULL, 0);
	c = nvram_get("il0macaddr");
	if (c)
		bcm43xx_aton(c, bcm->sprom.r1.il0mac);
	c = nvram_get("et1macaddr");
	if (c)
		bcm43xx_aton(c, bcm->sprom.r1.et1mac);
	c = nvram_get("pa0b0");
	if (c)
		bcm->sprom.r1.pa0b0 = simple_strtoul(c, NULL, 0);
	c = nvram_get("pa0b1");
	if (c)
		bcm->sprom.r1.pa0b1 = simple_strtoul(c, NULL, 0);
	c = nvram_get("pa0b2");
	if (c)
		bcm->sprom.r1.pa0b2 = simple_strtoul(c, NULL, 0);
	c = nvram_get("pa1b0");
	if (c)
		bcm->sprom.r1.pa1b0 = simple_strtoul(c, NULL, 0);
	c = nvram_get("pa1b1");
	if (c)
		bcm->sprom.r1.pa1b1 = simple_strtoul(c, NULL, 0);
	c = nvram_get("pa1b2");
	if (c)
		bcm->sprom.r1.pa1b2 = simple_strtoul(c, NULL, 0);
	c = nvram_get("boardrev");
	if (c)
		bcm->sprom.r1.board_rev = simple_strtoul(c, NULL, 0);
	if (0)
		goto out; /* suppress gcc warning about unused "out" */
#else /* CONFIG_BCM947XX */

	err = ssb_sprom_read(&bcm->ssb, &bcm->sprom, 0);
	if (err)
		goto out;

#endif /* CONFIG_BCM947XX */

	/* boardflags workarounds */
	if (bcm->board_vendor == PCI_VENDOR_ID_DELL &&
	    bcm->ssb.chip_id == 0x4301 &&
	    bcm->board_revision == 0x74)
		bcm->sprom.r1.boardflags_lo |= BCM43xx_BFL_BTCOEXIST;
	if (bcm->board_vendor == PCI_VENDOR_ID_APPLE &&
	    bcm->board_type == 0x4E &&
	    bcm->board_revision > 0x40)
		bcm->sprom.r1.boardflags_lo |= BCM43xx_BFL_PACTRL;

	/* Convert Antennagain values to Q5.2 */
	bcm->sprom.r1.antenna_gain_a <<= 2;
	bcm->sprom.r1.antenna_gain_bg <<= 2;

out:
	return err;
}

/* DummyTransmission function, as documented on 
 * http://bcm-specs.sipsolutions.net/DummyTransmission
 */
void bcm43xx_dummy_transmission(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	unsigned int i, max_loop;
	u16 value;
	u32 buffer[5] = {
		0x00000000,
		0x00D40000,
		0x00000000,
		0x01000000,
		0x00000000,
	};

	switch (phy->type) {
	case BCM43xx_PHYTYPE_A:
		max_loop = 0x1E;
		buffer[0] = 0x000201CC;
		break;
	case BCM43xx_PHYTYPE_B:
	case BCM43xx_PHYTYPE_G:
		max_loop = 0xFA;
		buffer[0] = 0x000B846E;
		break;
	default:
		assert(0);
		return;
	}

	for (i = 0; i < 5; i++)
		bcm43xx_ram_write(bcm, i * 4, buffer[i]);

	bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD); /* dummy read */

	bcm43xx_write16(bcm->wlcore, 0x0568, 0x0000);
	bcm43xx_write16(bcm->wlcore, 0x07C0, 0x0000);
	value = ((phy->type == BCM43xx_PHYTYPE_A) ? 1 : 0);
	bcm43xx_write16(bcm->wlcore, 0x050C, value);
	bcm43xx_write16(bcm->wlcore, 0x0508, 0x0000);
	bcm43xx_write16(bcm->wlcore, 0x050A, 0x0000);
	bcm43xx_write16(bcm->wlcore, 0x054C, 0x0000);
	bcm43xx_write16(bcm->wlcore, 0x056A, 0x0014);
	bcm43xx_write16(bcm->wlcore, 0x0568, 0x0826);
	bcm43xx_write16(bcm->wlcore, 0x0500, 0x0000);
	bcm43xx_write16(bcm->wlcore, 0x0502, 0x0030);

	if (phy->radio_ver == 0x2050 && phy->radio_rev <= 0x5)
		bcm43xx_radio_write16(bcm, 0x0051, 0x0017);
	for (i = 0x00; i < max_loop; i++) {
		value = bcm43xx_read16(bcm->wlcore, 0x050E);
		if (value & 0x0080)
			break;
		udelay(10);
	}
	for (i = 0x00; i < 0x0A; i++) {
		value = bcm43xx_read16(bcm->wlcore, 0x050E);
		if (value & 0x0400)
			break;
		udelay(10);
	}
	for (i = 0x00; i < 0x0A; i++) {
		value = bcm43xx_read16(bcm->wlcore, 0x0690);
		if (!(value & 0x0100))
			break;
		udelay(10);
	}
	if (phy->radio_ver == 0x2050 && phy->radio_rev <= 0x5)
		bcm43xx_radio_write16(bcm, 0x0051, 0x0037);
}

static void key_write(struct bcm43xx_private *bcm,
		      u8 index, u8 algorithm, const u8 *key)
{
	unsigned int i;
	u32 offset;
	u16 value;
	u16 kidx;

	/* Key index/algo block */
	kidx = index;
	if (kidx >= 4)
		kidx -= 4;
	value = ((kidx << 4) | algorithm);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_KEYIDXBLOCK +
			    (kidx * 2), value);

	/* Write the key to the Key Table Pointer offset */
	offset = bcm->ktp + (index * BCM43xx_SEC_KEYSIZE);
	for (i = 0; i < BCM43xx_SEC_KEYSIZE; i += 2) {
		value = key[i];
		value |= (u16)(key[i + 1]) << 8;
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
				    offset + i, value);
	}
}

static void keymac_write(struct bcm43xx_private *bcm,
			 u8 index, const u8 *addr)
{
	u32 addrtmp[2];

	/* We have two default TX keys and two default RX keys.
	 * Physical mac 0 is mapped to physical key 8.
	 * So we must adjust the index here.
	 */
	assert(index >= 4 + 4);
	index -= 8;

	addrtmp[0] = addr[0];
	addrtmp[0] |= ((u32)(addr[1]) << 8);
	addrtmp[0] |= ((u32)(addr[2]) << 16);
	addrtmp[0] |= ((u32)(addr[3]) << 24);
	addrtmp[1] = addr[4];
	addrtmp[1] |= ((u32)(addr[5]) << 8);

	if (bcm->wlcore->rev >= 5) {
		/* Receive match transmitter address mechanism */
		bcm43xx_shm_write32(bcm, BCM43xx_SHM_RCMTA,
				    (index * 2) + 0, addrtmp[0]);
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_RCMTA,
				    (index * 2) + 1, addrtmp[1]);
	} else {
		/* RXE (Receive Engine) and
		 * PSM (Programmable State Machine) mechanism
		 */
		if (index < 8) {
			/* TODO write to RCM 16, 19, 22 and 25 */
			TODO();
		} else {
			bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED,
					    BCM43xx_SHM_SH_PSM + (index * 6) + 0,
					    addrtmp[0]);
			bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
					    BCM43xx_SHM_SH_PSM + (index * 6) + 4,
					    addrtmp[1]);
		}
	}
}

static int key_write_common(struct bcm43xx_private *bcm,
			    u8 index, u8 algorithm,
			    struct ieee80211_key_conf *keyconf,
			    const u8 *mac_addr)
{
	u8 buf[BCM43xx_SEC_KEYSIZE];

	/* The "index" passed to this function is the
	 * absolute key table index.
	 */

	if ((index >= bcm->max_nr_keys) ||
	    (keyconf && (keyconf->keylen > BCM43xx_SEC_KEYSIZE)))
		return -EINVAL;

	memset(buf, 0, sizeof(buf));
	if (mac_addr)
		keymac_write(bcm, index, buf); /* First zero out mac. */
	if (keyconf)
		memcpy(buf, keyconf->key, keyconf->keylen);
	key_write(bcm, index, algorithm, buf);
	if (mac_addr)
		keymac_write(bcm, index, mac_addr);
	bcm->key[index].algorithm = algorithm;
	bcm->key[index].used = 1;
	bcm->key[index].enabled = 1;
	if (mac_addr)
		memcpy(bcm->key[index].address, mac_addr, 6);
	else
		memset(bcm->key[index].address, 0, 6);

	return 0;
}

static int bcm43xx_default_key_write(struct bcm43xx_private *bcm,
				     u8 index, u8 algorithm,
				     struct ieee80211_key_conf *key)
{
	int err;

	if (index > 3)
		return -EINVAL;

	/* Write default TX key */
	err = key_write_common(bcm, index, algorithm,
			       key, NULL);
	if (err)
		return err;
	/* Write default RX key */
	err = key_write_common(bcm, index + 4, algorithm,
			       key, NULL);
	key->hw_key_idx = index;

	return err;
}

static int bcm43xx_key_write(struct bcm43xx_private *bcm,
			     u8 algorithm,
			     struct ieee80211_key_conf *key,
			     const u8 *mac_addr)
{
	int err;
	u8 index;

	for (index = 4 + 4; index < bcm->max_nr_keys; index++) {
		if (!bcm->key[index].used)
			break;
	}
	if (index >= bcm->max_nr_keys)
		return -ENOBUFS;

	err = key_write_common(bcm, index, algorithm,
			       key, mac_addr);
	key->hw_key_idx = index;

	return err;
}

static void bcm43xx_clear_keys(struct bcm43xx_private *bcm)
{
	static const u8 zero[6] = { 0 };
	unsigned int i;

	for (i = 0; i < bcm->max_nr_keys; i++) {
		key_write_common(bcm, i, 0, NULL,
				 (i >= 4 + 4) ? zero : NULL);
		bcm->key[i].used = 0;
		bcm->key[i].enabled = 0;
		bcm->key[i].algorithm = 0;
	}
	dprintk(KERN_INFO PFX "Keys cleared\n");
}

/* http://bcm-specs.sipsolutions.net/80211CoreReset */
void bcm43xx_wireless_core_reset(struct bcm43xx_private *bcm, int connect_phy)
{
	u32 flags = 0x00040000;

	if (bcm43xx_status(bcm) == BCM43xx_STAT_SHUTTINGDOWN) {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
		                bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				& ~(BCM43xx_SBF_MAC_ENABLED | 0x00000002));
	} else {
		if (connect_phy)
			flags |= 0x20000000;
		bcm43xx_phy_connect(bcm, connect_phy);
		ssb_core_enable(bcm->wlcore, flags);
		bcm43xx_write16(bcm->wlcore, 0x03E6, 0x0000);
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
				bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				| BCM43xx_SBF_400);
	}
}

static void bcm43xx_wireless_core_disable(struct bcm43xx_private *bcm)
{
	bcm43xx_radio_turn_off(bcm);
	bcm43xx_write16(bcm->wlcore, 0x03E6, 0x00F4);
	ssb_core_disable(bcm->wlcore, 0);
}

/* Mark the current 80211 core inactive. */
static void bcm43xx_wireless_core_mark_inactive(struct bcm43xx_private *bcm)
{
	u32 sbtmstatelow;

	bcm43xx_interrupt_disable(bcm->wlcore, BCM43xx_IRQ_ALL);
	bcm43xx_radio_turn_off(bcm);
	sbtmstatelow = bcm43xx_read32(bcm->wlcore, SSB_TMSLOW);
	sbtmstatelow &= 0xDFF5FFFF;
	sbtmstatelow |= 0x000A0000;
	bcm43xx_write32(bcm->wlcore, SSB_TMSLOW, sbtmstatelow);
	udelay(1);
	sbtmstatelow = bcm43xx_read32(bcm->wlcore, SSB_TMSLOW);
	sbtmstatelow &= 0xFFF5FFFF;
	sbtmstatelow |= 0x00080000;
	bcm43xx_write32(bcm->wlcore, SSB_TMSLOW, sbtmstatelow);
	udelay(1);
}

static void handle_irq_transmit_status(struct bcm43xx_private *bcm)
{
	u32 v0, v1;
	u16 tmp;
	struct bcm43xx_txstatus stat;

	while (1) {
		v0 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_XMITSTAT_0);
		if (!(v0 & 0x00000001))
			break;
		v1 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_XMITSTAT_1);

		stat.cookie = (v0 >> 16);
		stat.seq = (v1 & 0x0000FFFF);
		stat.phy_stat = ((v1 & 0x00FF0000) >> 16);
		tmp = (v0 & 0x0000FFFF);
		stat.frame_count = ((tmp & 0xF000) >> 12);
		stat.rts_count = ((tmp & 0x0F00) >> 8);
		stat.supp_reason = ((tmp & 0x001C) >> 2);
		stat.pm_indicated = !!(tmp & 0x0080);
		stat.intermediate = !!(tmp & 0x0040);
		stat.for_ampdu = !!(tmp & 0x0020);
		stat.acked = !!(tmp & 0x0002);

		bcm43xx_handle_txstatus(bcm, &stat);
	}
}

static void drain_txstatus_queue(struct bcm43xx_private *bcm)
{
	u32 dummy;

	if (bcm->wlcore->rev < 5)
		return;
	/* Read all entries from the microcode TXstatus FIFO
	 * and throw them away.
	 */
	while (1) {
		dummy = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_XMITSTAT_0);
		if (!(dummy & 0x00000001))
			break;
		dummy = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_XMITSTAT_1);
	}
}

static u32 bcm43xx_jssi_read(struct bcm43xx_private *bcm)
{
	u32 val = 0;

	switch (bcm43xx_current_phy(bcm)->fw) {
	case BCM43xx_FW_3:
		val = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, 0x40A);
		val <<= 16;
		val |= bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, 0x408);
		break;
	case BCM43xx_FW_4:
		val = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, 0x08A);
		val <<= 16;
		val |= bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, 0x088);
		break;
	default:
		assert(0);
	}

	return val;
}

static void bcm43xx_jssi_write(struct bcm43xx_private *bcm, u32 jssi)
{
	switch (bcm43xx_current_phy(bcm)->fw) {
	case BCM43xx_FW_3:
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x408,
				    (jssi & 0x0000FFFF));
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x40A,
				    (jssi & 0xFFFF0000) >> 16);
		break;
	case BCM43xx_FW_4:
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x088,
				    (jssi & 0x0000FFFF));
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x08A,
				    (jssi & 0xFFFF0000) >> 16);
		break;
	default:
		assert(0);
	}
}

static void bcm43xx_generate_noise_sample(struct bcm43xx_private *bcm)
{
	bcm43xx_jssi_write(bcm, 0x7F7F7F7F);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD,
			bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD)
			| (1 << 4));
	assert(bcm->noisecalc.core_at_start == bcm->wlcore);
	assert(bcm->noisecalc.channel_at_start == bcm43xx_current_phy(bcm)->channel);
}

static void bcm43xx_calculate_link_quality(struct bcm43xx_private *bcm)
{
	/* Top half of Link Quality calculation. */

	if (bcm->noisecalc.calculation_running)
		return;
	bcm->noisecalc.core_at_start = bcm->wlcore;
	bcm->noisecalc.channel_at_start = bcm43xx_current_phy(bcm)->channel;
	bcm->noisecalc.calculation_running = 1;
	bcm->noisecalc.nr_samples = 0;

	bcm43xx_generate_noise_sample(bcm);
}

static void handle_irq_noise(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	u16 tmp;
	u8 noise[4];
	u8 i, j;
	s32 average;

	/* Bottom half of Link Quality calculation. */

	assert(bcm->noisecalc.calculation_running);
	if (bcm->noisecalc.core_at_start != bcm->wlcore ||
	    bcm->noisecalc.channel_at_start != phy->channel)
		goto drop_calculation;
	*((u32 *)noise) = cpu_to_le32(bcm43xx_jssi_read(bcm));
	if (noise[0] == 0x7F || noise[1] == 0x7F ||
	    noise[2] == 0x7F || noise[3] == 0x7F)
		goto generate_new;

	/* Get the noise samples. */
	assert(bcm->noisecalc.nr_samples < 8);
	i = bcm->noisecalc.nr_samples;
	noise[0] = limit_value(noise[0], 0, ARRAY_SIZE(phy->nrssi_lt) - 1);
	noise[1] = limit_value(noise[1], 0, ARRAY_SIZE(phy->nrssi_lt) - 1);
	noise[2] = limit_value(noise[2], 0, ARRAY_SIZE(phy->nrssi_lt) - 1);
	noise[3] = limit_value(noise[3], 0, ARRAY_SIZE(phy->nrssi_lt) - 1);
	bcm->noisecalc.samples[i][0] = phy->nrssi_lt[noise[0]];
	bcm->noisecalc.samples[i][1] = phy->nrssi_lt[noise[1]];
	bcm->noisecalc.samples[i][2] = phy->nrssi_lt[noise[2]];
	bcm->noisecalc.samples[i][3] = phy->nrssi_lt[noise[3]];
	bcm->noisecalc.nr_samples++;
	if (bcm->noisecalc.nr_samples == 8) {
		/* Calculate the Link Quality by the noise samples. */
		average = 0;
		for (i = 0; i < 8; i++) {
			for (j = 0; j < 4; j++)
				average += bcm->noisecalc.samples[i][j];
		}
		average /= (8 * 4);
		average *= 125;
		average += 64;
		average /= 128;
		tmp = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, 0x40C);
		tmp = (tmp / 128) & 0x1F;
		if (tmp >= 8)
			average += 2;
		else
			average -= 25;
		if (tmp == 8)
			average -= 72;
		else
			average -= 48;

		bcm->stats.link_noise = average;
drop_calculation:
		bcm->noisecalc.calculation_running = 0;
		return;
	}
generate_new:
	bcm43xx_generate_noise_sample(bcm);
}

static void handle_irq_tbtt_indication(struct bcm43xx_private *bcm)
{
	if (bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_AP)) {
		///TODO: PS TBTT
	} else {
		if (1/*FIXME: the last PSpoll frame was sent successfully */)
			bcm43xx_power_saving_ctl_bits(bcm, -1, -1);
	}
	bcm->reg124_set_0x4 = 0;
	if (bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_IBSS))
		bcm->reg124_set_0x4 = 1;
}

static void handle_irq_atim_end(struct bcm43xx_private *bcm)
{
	if (!bcm->reg124_set_0x4 /*FIXME rename this variable*/)
		return;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD,
			bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD)
			| 0x4);
}

static void handle_irq_pmq(struct bcm43xx_private *bcm)
{
	u32 tmp;

	//TODO: AP mode.

	while (1) {
		tmp = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_PS_STATUS);
		if (!(tmp & 0x00000008))
			break;
	}
	/* 16bit write is odd, but correct. */
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_PS_STATUS, 0x0002);
}

static void bcm43xx_write_template_common(struct bcm43xx_private *bcm,
					  const u8* data, u16 size,
					  u16 ram_offset,
					  u16 shm_size_offset, u8 rate)
{
	u32 i, tmp;
	struct bcm43xx_plcp_hdr4 plcp;

	plcp.data = 0;
	bcm43xx_generate_plcp_hdr(&plcp, size + FCS_LEN, rate);
	bcm43xx_ram_write(bcm, ram_offset, le32_to_cpu(plcp.data));
	ram_offset += sizeof(u32);
	/* The PLCP is 6 bytes long, but we only wrote 4 bytes, yet.
	 * So leave the first two bytes of the next write blank.
	 */
	tmp = (u32)(data[0]) << 16;
	tmp |= (u32)(data[1]) << 24;
	bcm43xx_ram_write(bcm, ram_offset, tmp);
	ram_offset += sizeof(u32);
	for (i = 2; i < size; i += sizeof(u32)) {
		tmp = (u32)(data[i + 0]);
		if (i + 1 < size)
			tmp |= (u32)(data[i + 1]) << 8;
		if (i + 2 < size)
			tmp |= (u32)(data[i + 2]) << 16;
		if (i + 3 < size)
			tmp |= (u32)(data[i + 3]) << 24;
		bcm43xx_ram_write(bcm, ram_offset + i - 2, tmp);
	}
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, shm_size_offset,
			    size + sizeof(struct bcm43xx_plcp_hdr6));
}

static void bcm43xx_write_beacon_template(struct bcm43xx_private *bcm,
					  u16 ram_offset,
					  u16 shm_size_offset, u8 rate)
{
	int len;
	const u8 *data;

	assert(bcm->cached_beacon);
	len = min((size_t)bcm->cached_beacon->len,
		  0x200 - sizeof(struct bcm43xx_plcp_hdr6));
	data = (const u8 *)(bcm->cached_beacon->data);
	bcm43xx_write_template_common(bcm, data,
				      len, ram_offset,
				      shm_size_offset, rate);
}

static void bcm43xx_write_probe_resp_plcp(struct bcm43xx_private *bcm,
					  u16 shm_offset, u16 size, u8 rate)
{
	struct bcm43xx_plcp_hdr4 plcp;
	u32 tmp;
	u16 packet_time;

	plcp.data = 0;
	bcm43xx_generate_plcp_hdr(&plcp, size + FCS_LEN, rate);
	/*
	 * 144 + 48 + 10 = preamble + PLCP + SIFS,
	 * taken from d80211 timings calculation.
	 *
	 * FIXME: long preamble assumed!
	 *
	 */
	packet_time = 202 + (size + FCS_LEN) * 16 / rate;
	if ((size + FCS_LEN) * 16 % rate >= rate / 2)
		++packet_time;

	/* Write PLCP in two parts and timing for packet transfer */
	tmp = le32_to_cpu(plcp.data);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, shm_offset,
			    tmp & 0xFFFF);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, shm_offset + 2,
			    tmp >> 16);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, shm_offset + 6,
			    packet_time);
}

/* Instead of using custom probe response template, this function
 * just patches custom beacon template by:
 * 1) Changing packet type
 * 2) Patching duration field
 * 3) Stripping TIM
 */
static u8 * bcm43xx_generate_probe_resp(struct bcm43xx_private *bcm,
					u16* dest_size, u8 rate)
{
	const u8 *src_data;
	u8 *dest_data;
	u16 src_size, elem_size, src_pos, dest_pos, tmp;

	assert(bcm->cached_beacon);
	src_size = bcm->cached_beacon->len;
	src_data = (const u8*)bcm->cached_beacon->data;

	if (unlikely(src_size < 0x24)) {
		dprintk(KERN_ERR PFX "bcm43xx_generate_probe_resp: "
				     "invalid beacon\n");
		return NULL;
	}

	dest_data = kmalloc(src_size, GFP_ATOMIC);
	if (unlikely(!dest_data))
		return NULL;

	/* 0x24 is offset of first variable-len Information-Element
	 * in beacon frame.
	 */
	memcpy(dest_data, src_data, 0x24);
	src_pos = dest_pos = 0x24;
	for ( ; src_pos < src_size - 2; src_pos += elem_size) {
		elem_size = src_data[src_pos + 1] + 2;
		if (src_data[src_pos] != 0x05) { /* TIM */
			memcpy(dest_data + dest_pos, src_data + src_pos,
			       elem_size);
			dest_pos += elem_size;
		}
	}
	*dest_size = dest_pos;

	/* Set the frame control. */
	dest_data[0] = (IEEE80211_FTYPE_MGMT |
			IEEE80211_STYPE_PROBE_RESP);
	dest_data[1] = 0;

	/* Set the duration field.
	 *
	 * 144 + 48 + 10 = preamble + PLCP + SIFS,
	 * taken from d80211 timings calculation.
	 *
	 * FIXME: long preamble assumed!
	 *
	 */
	tmp = 202 + (14 + FCS_LEN) * 16 / rate;
	if ((14 + FCS_LEN) * 16 % rate >= rate / 2)
		++tmp;

	dest_data[2] = tmp & 0xFF;
	dest_data[3] = (tmp >> 8) & 0xFF;

	return dest_data;
}

static void bcm43xx_write_probe_resp_template(struct bcm43xx_private *bcm,
					      u16 ram_offset,
					      u16 shm_size_offset, u8 rate)
{
	u8* probe_resp_data;
	u16 size;

	assert(bcm->cached_beacon);
	size = bcm->cached_beacon->len;
	probe_resp_data = bcm43xx_generate_probe_resp(bcm, &size, rate);
	if (unlikely(!probe_resp_data))
		return;

	/* Looks like PLCP headers plus packet timings are stored for
	 * all possible basic rates
	 */
	bcm43xx_write_probe_resp_plcp(bcm, 0x31A, size,
				      BCM43xx_CCK_RATE_1MB);
	bcm43xx_write_probe_resp_plcp(bcm, 0x32C, size,
				      BCM43xx_CCK_RATE_2MB);
	bcm43xx_write_probe_resp_plcp(bcm, 0x33E, size,
				      BCM43xx_CCK_RATE_5MB);
	bcm43xx_write_probe_resp_plcp(bcm, 0x350, size,
				      BCM43xx_CCK_RATE_11MB);

	size = min((size_t)size,
		   0x200 - sizeof(struct bcm43xx_plcp_hdr6));
	bcm43xx_write_template_common(bcm, probe_resp_data,
				      size, ram_offset,
				      shm_size_offset, rate);
	kfree(probe_resp_data);
}

static int bcm43xx_refresh_cached_beacon(struct bcm43xx_private *bcm,
					 struct sk_buff *beacon)
{
	if (bcm->cached_beacon)
		kfree_skb(bcm->cached_beacon);
	bcm->cached_beacon = beacon;

	return 0;
}

static void bcm43xx_update_templates(struct bcm43xx_private *bcm)
{
	u32 status;

	assert(bcm->cached_beacon);

	bcm43xx_write_beacon_template(bcm, 0x68, 0x18,
				      BCM43xx_CCK_RATE_1MB);
	bcm43xx_write_beacon_template(bcm, 0x468, 0x1A,
				      BCM43xx_CCK_RATE_1MB);
	bcm43xx_write_probe_resp_template(bcm, 0x268, 0x4A,
					  BCM43xx_CCK_RATE_11MB);

	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD);
	status |= 0x03;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD, status);
}

static void bcm43xx_refresh_templates(struct bcm43xx_private *bcm,
				      struct sk_buff *beacon)
{
	int err;

	err = bcm43xx_refresh_cached_beacon(bcm, beacon);
	if (unlikely(err))
		return;
	bcm43xx_update_templates(bcm);
}

static void bcm43xx_set_ssid(struct bcm43xx_private *bcm,
			     const u8 *ssid, u8 ssid_len)
{
	u32 tmp;
	u16 i, len;

	len = min((u16)ssid_len, (u16)0x100);
	for (i = 0; i < len; i += sizeof(u32)) {
		tmp = (u32)(ssid[i + 0]);
		if (i + 1 < len)
			tmp |= (u32)(ssid[i + 1]) << 8;
		if (i + 2 < len)
			tmp |= (u32)(ssid[i + 2]) << 16;
		if (i + 3 < len)
			tmp |= (u32)(ssid[i + 3]) << 24;
		bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED,
				    0x380 + i, tmp);
	}
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    0x48, len);
}

static void bcm43xx_set_beacon_int(struct bcm43xx_private *bcm, u16 beacon_int)
{
	bcm43xx_time_lock(bcm);
	if (bcm->wlcore->rev >= 3) {
		bcm43xx_write32(bcm->wlcore, 0x188, (beacon_int << 16));
	} else {
		bcm43xx_write16(bcm->wlcore, 0x606, (beacon_int >> 6));
		bcm43xx_write16(bcm->wlcore, 0x610, beacon_int);
	}
	bcm43xx_time_unlock(bcm);
}

static void handle_irq_beacon(struct bcm43xx_private *bcm)
{
	u32 status;

	if (!bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_AP))
		return;

	bcm->irq_savedstate &= ~BCM43xx_IRQ_BEACON;
	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD);

	if (!bcm->cached_beacon || ((status & 0x1) && (status & 0x2))) {
		/* ACK beacon IRQ. */
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON,
				BCM43xx_IRQ_BEACON);
		bcm->irq_savedstate |= BCM43xx_IRQ_BEACON;
		if (bcm->cached_beacon)
			kfree_skb(bcm->cached_beacon);
		bcm->cached_beacon = NULL;
		return;
	}
	if (!(status & 0x1)) {
		bcm43xx_write_beacon_template(bcm, 0x68, 0x18,
					      BCM43xx_CCK_RATE_1MB);
		status |= 0x1;
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD,
				status);
	}
	if (!(status & 0x2)) {
		bcm43xx_write_beacon_template(bcm, 0x468, 0x1A,
					      BCM43xx_CCK_RATE_1MB);
		status |= 0x2;
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS2_BITFIELD,
				status);
	}
}

static void handle_irq_ucode_debug(struct bcm43xx_private *bcm)
{
	//TODO
}

/* Interrupt handler bottom-half */
static void bcm43xx_interrupt_tasklet(struct bcm43xx_private *bcm)
{
	u32 reason;
	u32 dma_reason[ARRAY_SIZE(bcm->dma_reason)];
	u32 merged_dma_reason = 0;
	int i, activity = 0;
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	reason = bcm->irq_reason;
	for (i = 0; i < ARRAY_SIZE(dma_reason); i++) {
		dma_reason[i] = bcm->dma_reason[i];
		merged_dma_reason |= dma_reason[i];
	}

	if (unlikely(reason & BCM43xx_IRQ_MAC_TXERR))
		printkl(KERN_ERR PFX "MAC transmission error\n");

	if (unlikely(reason & BCM43xx_IRQ_PHY_TXERR))
		printkl(KERN_ERR PFX "PHY transmission error\n");

	if (unlikely(merged_dma_reason & (BCM43xx_DMAIRQ_FATALMASK |
					  BCM43xx_DMAIRQ_NONFATALMASK))) {
		if (merged_dma_reason & BCM43xx_DMAIRQ_FATALMASK) {
			printkl(KERN_ERR PFX "FATAL ERROR: Fatal DMA error: "
					     "0x%08X, 0x%08X, 0x%08X, "
					     "0x%08X, 0x%08X, 0x%08X\n",
			        dma_reason[0], dma_reason[1],
				dma_reason[2], dma_reason[3],
				dma_reason[4], dma_reason[5]);
			bcm43xx_controller_restart(bcm, "DMA error");
			mmiowb();
			spin_unlock_irqrestore(&bcm->irq_lock, flags);
			return;
		}
		if (merged_dma_reason & BCM43xx_DMAIRQ_NONFATALMASK) {
			printkl(KERN_ERR PFX "DMA error: "
					     "0x%08X, 0x%08X, 0x%08X, "
					     "0x%08X, 0x%08X, 0x%08X\n",
			        dma_reason[0], dma_reason[1],
				dma_reason[2], dma_reason[3],
				dma_reason[4], dma_reason[5]);
		}
	}

	if (unlikely(reason & BCM43xx_IRQ_UCODE_DEBUG))
		handle_irq_ucode_debug(bcm);
	if (reason & BCM43xx_IRQ_TBTT_INDI)
		handle_irq_tbtt_indication(bcm);
	if (reason & BCM43xx_IRQ_ATIM_END)
		handle_irq_atim_end(bcm);
	if (reason & BCM43xx_IRQ_BEACON)
		handle_irq_beacon(bcm);
	if (reason & BCM43xx_IRQ_PMQ)
		handle_irq_pmq(bcm);
	if (reason & BCM43xx_IRQ_TXFIFO_FLUSH_OK)
		;/*TODO*/
	if (reason & BCM43xx_IRQ_NOISESAMPLE_OK)
		handle_irq_noise(bcm);

	/* Check the DMA reason registers for received data. */
	if (dma_reason[0] & BCM43xx_DMAIRQ_RX_DONE) {
		if (bcm43xx_using_pio(bcm))
			bcm43xx_pio_rx(bcm43xx_current_pio(bcm)->queue0);
		else
			bcm43xx_dma_rx(bcm43xx_current_dma(bcm)->rx_ring0);
		/* We intentionally don't set "activity" to 1, here. */
	}
	assert(!(dma_reason[1] & BCM43xx_DMAIRQ_RX_DONE));
	assert(!(dma_reason[2] & BCM43xx_DMAIRQ_RX_DONE));
	if (dma_reason[3] & BCM43xx_DMAIRQ_RX_DONE) {
		if (bcm43xx_using_pio(bcm))
			bcm43xx_pio_rx(bcm43xx_current_pio(bcm)->queue3);
		else
			bcm43xx_dma_rx(bcm43xx_current_dma(bcm)->rx_ring3);
		activity = 1;
	}
	assert(!(dma_reason[4] & BCM43xx_DMAIRQ_RX_DONE));
	assert(!(dma_reason[5] & BCM43xx_DMAIRQ_RX_DONE));

	if (reason & BCM43xx_IRQ_TX_OK) {
		handle_irq_transmit_status(bcm);
		activity = 1;
		//TODO: In AP mode, this also causes sending of powersave responses.
	}

	if (!modparam_noleds)
		bcm43xx_leds_update(bcm, activity);
	bcm43xx_interrupt_enable(bcm->wlcore, bcm->irq_savedstate);
	mmiowb();
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
}

static void pio_irq_workaround(struct bcm43xx_private *bcm,
			       u16 base, int queueidx)
{
	u16 rxctl;

	rxctl = bcm43xx_read16(bcm->wlcore, base + BCM43xx_PIO_RXCTL);
	if (rxctl & BCM43xx_PIO_RXCTL_DATAAVAILABLE)
		bcm->dma_reason[queueidx] |= BCM43xx_DMAIRQ_RX_DONE;
	else
		bcm->dma_reason[queueidx] &= ~BCM43xx_DMAIRQ_RX_DONE;
}

static void bcm43xx_interrupt_ack(struct bcm43xx_private *bcm, u32 reason)
{
	if (bcm43xx_using_pio(bcm) &&
	    (bcm->wlcore->rev < 3) &&
	    (!(reason & BCM43xx_IRQ_PIO_WORKAROUND))) {
		/* Apply a PIO specific workaround to the dma_reasons */
		pio_irq_workaround(bcm, BCM43xx_MMIO_PIO1_BASE, 0);
		pio_irq_workaround(bcm, BCM43xx_MMIO_PIO2_BASE, 1);
		pio_irq_workaround(bcm, BCM43xx_MMIO_PIO3_BASE, 2);
		pio_irq_workaround(bcm, BCM43xx_MMIO_PIO4_BASE, 3);
	}

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON, reason);

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA0_REASON,
			bcm->dma_reason[0]);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA1_REASON,
			bcm->dma_reason[1]);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA2_REASON,
			bcm->dma_reason[2]);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA3_REASON,
			bcm->dma_reason[3]);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA4_REASON,
			bcm->dma_reason[4]);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA5_REASON,
			bcm->dma_reason[5]);
}

/* Interrupt handler top-half */
static irqreturn_t bcm43xx_interrupt_handler(int irq, void *dev_id)
{
	irqreturn_t ret = IRQ_HANDLED;
	struct bcm43xx_private *bcm = dev_id;
	u32 reason;

	if (!bcm)
		return IRQ_NONE;

	spin_lock(&bcm->irq_lock);

	assert(bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED);
	assert(bcm->wlcore->cc == SSB_CC_80211);

	reason = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON);
	if (reason == 0xffffffff) {
		/* irq not for us (shared irq) */
		ret = IRQ_NONE;
		goto out;
	}
	reason &= bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_MASK);
	if (!reason)
		goto out;

	bcm->dma_reason[0] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA0_REASON)
			     & 0x0001DC00;
	bcm->dma_reason[1] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA1_REASON)
			     & 0x0000DC00;
	bcm->dma_reason[2] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA2_REASON)
			     & 0x0000DC00;
	bcm->dma_reason[3] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA3_REASON)
			     & 0x0001DC00;
	bcm->dma_reason[4] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA4_REASON)
			     & 0x0000DC00;
	bcm->dma_reason[5] = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_DMA5_REASON)
			     & 0x0000DC00;

	bcm43xx_interrupt_ack(bcm, reason);
	/* disable all IRQs. They are enabled again in the bottom half. */
	bcm->irq_savedstate = bcm43xx_interrupt_disable(bcm->wlcore, BCM43xx_IRQ_ALL);
	/* save the reason code and call our bottom half. */
	bcm->irq_reason = reason;
	tasklet_schedule(&bcm->isr_tasklet);
out:
	mmiowb();
	spin_unlock(&bcm->irq_lock);

	return ret;
}

static void bcm43xx_release_firmware(struct bcm43xx_private *bcm, int force)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);

	if (bcm->firmware_norelease && !force)
		return; /* Suspending or controller reset. */
	release_firmware(phy->ucode);
	phy->ucode = NULL;
	release_firmware(phy->pcm);
	phy->pcm = NULL;
	release_firmware(phy->initvals0);
	phy->initvals0 = NULL;
	release_firmware(phy->initvals1);
	phy->initvals1 = NULL;
}

static int bcm43xx_request_firmware(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	u8 rev = bcm->wlcore->rev;
	int err = 0;
	int nr;
	char buf[22 + sizeof(modparam_fwpostfix) - 1] = { 0 };

	if (!phy->ucode) {
		snprintf(buf, ARRAY_SIZE(buf), "bcm43xx_microcode%d%s.fw",
			 (rev >= 5 ? 5 : rev),
			 modparam_fwpostfix);
		err = request_firmware(&phy->ucode, buf, &bcm->ssb.pci_dev->dev);
		if (err) {
			printk(KERN_ERR PFX 
			       "Error: Microcode \"%s\" not available or load failed.\n",
			        buf);
			goto error;
		}
	}

	if (!phy->pcm) {
		snprintf(buf, ARRAY_SIZE(buf),
			 "bcm43xx_pcm%d%s.fw",
			 (rev < 5 ? 4 : 5),
			 modparam_fwpostfix);
		err = request_firmware(&phy->pcm, buf, &bcm->ssb.pci_dev->dev);
		if (err) {
			printk(KERN_ERR PFX
			       "Error: PCM \"%s\" not available or load failed.\n",
			       buf);
			goto error;
		}
	}

	if (!phy->initvals0) {
		if (rev == 2 || rev == 4) {
			switch (phy->type) {
			case BCM43xx_PHYTYPE_A:
				nr = 3;
				break;
			case BCM43xx_PHYTYPE_B:
			case BCM43xx_PHYTYPE_G:
				nr = 1;
				break;
			default:
				goto err_noinitval;
			}
		
		} else if (rev >= 5) {
			switch (phy->type) {
			case BCM43xx_PHYTYPE_A:
				nr = 7;
				break;
			case BCM43xx_PHYTYPE_B:
			case BCM43xx_PHYTYPE_G:
				nr = 5;
				break;
			default:
				goto err_noinitval;
			}
		} else
			goto err_noinitval;
		snprintf(buf, ARRAY_SIZE(buf), "bcm43xx_initval%02d%s.fw",
			 nr, modparam_fwpostfix);

		err = request_firmware(&phy->initvals0, buf, &bcm->ssb.pci_dev->dev);
		if (err) {
			printk(KERN_ERR PFX 
			       "Error: InitVals \"%s\" not available or load failed.\n",
			        buf);
			goto error;
		}
		if (phy->initvals0->size % sizeof(struct bcm43xx_initval)) {
			printk(KERN_ERR PFX "InitVals fileformat error.\n");
			goto error;
		}
	}

	if (!phy->initvals1) {
		if (rev >= 5) {
			u32 sbtmstatehigh;

			switch (phy->type) {
			case BCM43xx_PHYTYPE_A:
				sbtmstatehigh = bcm43xx_read32(bcm->wlcore,
							       SSB_TMSHIGH);
				if (sbtmstatehigh & 0x00010000)
					nr = 9;
				else
					nr = 10;
				break;
			case BCM43xx_PHYTYPE_B:
			case BCM43xx_PHYTYPE_G:
					nr = 6;
				break;
			default:
				goto err_noinitval;
			}
			snprintf(buf, ARRAY_SIZE(buf), "bcm43xx_initval%02d%s.fw",
				 nr, modparam_fwpostfix);

			err = request_firmware(&phy->initvals1, buf, &bcm->ssb.pci_dev->dev);
			if (err) {
				printk(KERN_ERR PFX 
				       "Error: InitVals \"%s\" not available or load failed.\n",
			        	buf);
				goto error;
			}
			if (phy->initvals1->size % sizeof(struct bcm43xx_initval)) {
				printk(KERN_ERR PFX "InitVals fileformat error.\n");
				goto error;
			}
		}
	}

out:
	return err;
error:
	bcm43xx_release_firmware(bcm, 1);
	goto out;
err_noinitval:
	printk(KERN_ERR PFX "Error: No InitVals available!\n");
	err = -ENOENT;
	goto error;
}

static int bcm43xx_upload_microcode(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	const u32 *data;
	unsigned int i, len;
	u16 fwrev, fwpatch, fwdate, fwtime;
	u32 tmp;
	int err = 0;

	/* Upload Microcode. */
	data = (u32 *)(phy->ucode->data);
	len = phy->ucode->size / sizeof(u32);
	bcm43xx_shm_control_word(bcm,
				 BCM43xx_SHM_UCODE | BCM43xx_SHM_AUTOINC_W,
				 0x0000);
	for (i = 0; i < len; i++) {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_SHM_DATA,
				be32_to_cpu(data[i]));
		udelay(10);
	}

	/* Upload PCM data. */
	data = (u32 *)(phy->pcm->data);
	len = phy->pcm->size / sizeof(u32);
	bcm43xx_shm_control_word(bcm, BCM43xx_SHM_HW, 0x01ea);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_SHM_DATA, 0x00004000);
	//FIXME: Why no autoinc bit here?
	bcm43xx_shm_control_word(bcm, BCM43xx_SHM_HW /*| BCM43xx_SHM_AUTOINC_W*/,
				 0x01eb);
	for (i = 0; i < len; i++) {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_SHM_DATA,
				be32_to_cpu(data[i]));
		udelay(10);
	}

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON, BCM43xx_IRQ_ALL);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, 0x00020402);

	/* Wait for the microcode to load and respond */
	i = 0;
	while (1) {
		tmp = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON);
		if (tmp == BCM43xx_IRQ_MAC_SUSPENDED)
			break;
		i++;
		if (i >= BCM43xx_IRQWAIT_MAX_RETRIES) {
			printk(KERN_ERR PFX "Microcode not responding\n");
			err = -ENODEV;
			goto out;
		}
		udelay(10);
	}
	bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON); /* dummy read */

	/* Get and check the revisions. */
	fwrev = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				   BCM43xx_SHM_SH_UCODEREV);
	fwpatch = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				     BCM43xx_SHM_SH_UCODEPATCH);
	fwdate = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				    BCM43xx_SHM_SH_UCODEDATE);
	fwtime = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				    BCM43xx_SHM_SH_UCODETIME);

	phy->fw = BCM43xx_FW_3;
	if (fwrev > 0x128)
		phy->fw = BCM43xx_FW_4;
	printk(KERN_DEBUG PFX "firmware revision %X, patchlevel %X, "
			      "date 20%.2i-%.2i-%.2i %.2i:%.2i:%.2i\n",
	       fwrev, fwpatch,
	       (fwdate >> 12) & 0xF, (fwdate >> 8) & 0xF, fwdate & 0xFF,
	       (fwtime >> 11) & 0x1F, (fwtime >> 5) & 0x3F, fwtime & 0x1F);

	switch (phy->fw) {
	case BCM43xx_FW_3:
		phy->txhdr_size = sizeof(struct bcm43xx_txhdr_fw3);
		break;
	case BCM43xx_FW_4:
		phy->txhdr_size = sizeof(struct bcm43xx_txhdr_fw4);
		break;
	default:
		assert(0);
	}

out:
	return err;
}

static int bcm43xx_write_initvals(struct bcm43xx_private *bcm,
				  const struct bcm43xx_initval *data,
				  const unsigned int len)
{
	u16 offset, size;
	u32 value;
	unsigned int i;

	for (i = 0; i < len; i++) {
		offset = be16_to_cpu(data[i].offset);
		size = be16_to_cpu(data[i].size);
		value = be32_to_cpu(data[i].value);

		if (unlikely(offset >= 0x1000))
			goto err_format;
		if (size == 2) {
			if (unlikely(value & 0xFFFF0000))
				goto err_format;
			bcm43xx_write16(bcm->wlcore, offset, (u16)value);
		} else if (size == 4) {
			bcm43xx_write32(bcm->wlcore, offset, value);
		} else
			goto err_format;
	}

	return 0;

err_format:
	printk(KERN_ERR PFX "InitVals (bcm43xx_initvalXX.fw) file-format error. "
			    "Please fix your bcm43xx firmware files.\n");
	return -EPROTO;
}

static int bcm43xx_upload_initvals(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	int err;

	err = bcm43xx_write_initvals(bcm, (struct bcm43xx_initval *)phy->initvals0->data,
				     phy->initvals0->size / sizeof(struct bcm43xx_initval));
	if (err)
		goto out;
	if (phy->initvals1) {
		err = bcm43xx_write_initvals(bcm, (struct bcm43xx_initval *)phy->initvals1->data,
					     phy->initvals1->size / sizeof(struct bcm43xx_initval));
		if (err)
			goto out;
	}
out:
	return err;
}

static int bcm43xx_initialize_irq(struct bcm43xx_private *bcm)
{
	int err;

	bcm->irq = bcm->ssb.pci_dev->irq;
	err = request_irq(bcm->irq, bcm43xx_interrupt_handler,
			  IRQF_SHARED, KBUILD_MODNAME, bcm);
	if (err)
		printk(KERN_ERR PFX "Cannot register IRQ%d\n", bcm->irq);

	return err;
}

/* Initialize the GPIOs
 * http://bcm-specs.sipsolutions.net/GPIO
 */
static int bcm43xx_gpio_init(struct bcm43xx_private *bcm)
{
	struct ssb_core *gpiocore;
	u32 mask, set;

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
			bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
			& 0xFFFF3FFF);

	bcm43xx_leds_switch_all(bcm, 0);
	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK,
			bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK)
			| 0x000F);

	mask = 0x0000001F;
	set = 0x0000000F;
	if (bcm->ssb.chip_id == 0x4301) {
		mask |= 0x0060;
		set |= 0x0060;
	}
	if (0 /* FIXME: conditional unknown */) {
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK,
				bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK)
				| 0x0100);
		mask |= 0x0180;
		set |= 0x0180;
	}
	if (bcm->sprom.r1.boardflags_lo & BCM43xx_BFL_PACTRL) {
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK,
				bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_GPIO_MASK)
				| 0x0200);
		mask |= 0x0200;
		set |= 0x0200;
	}
	if (bcm->wlcore->rev >= 2)
		mask  |= 0x0010; /* FIXME: This is redundant. */

	gpiocore = bcm->chipcommoncore ? : bcm->pcicore;
	bcm43xx_write32(gpiocore, BCM43xx_GPIO_CONTROL,
	                (bcm43xx_read32(gpiocore, BCM43xx_GPIO_CONTROL)
			 & mask) | set);

	return 0;
}

/* Turn off all GPIO stuff. Call this on module unload, for example. */
static void bcm43xx_gpio_cleanup(struct bcm43xx_private *bcm)
{
	struct ssb_core *gpiocore;

	gpiocore = bcm->chipcommoncore ? : bcm->pcicore;
	bcm43xx_write32(gpiocore, BCM43xx_GPIO_CONTROL, 0x00000000);
}

/* http://bcm-specs.sipsolutions.net/EnableMac */
void bcm43xx_mac_enable(struct bcm43xx_private *bcm)
{
	bcm->mac_suspended--;
	assert(bcm->mac_suspended >= 0);
	if (bcm->mac_suspended == 0) {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
		                bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				| BCM43xx_SBF_MAC_ENABLED);
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON,
				BCM43xx_IRQ_MAC_SUSPENDED);
		bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD); /* dummy read */
		bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON); /* dummy read */
		bcm43xx_power_saving_ctl_bits(bcm, -1, -1);
	}
}

/* http://bcm-specs.sipsolutions.net/SuspendMAC */
void bcm43xx_mac_suspend(struct bcm43xx_private *bcm)
{
	int i;
	u32 tmp;

	assert(bcm->mac_suspended >= 0);
	if (bcm->mac_suspended == 0) {
		bcm43xx_power_saving_ctl_bits(bcm, -1, 1);
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
		                bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				& ~BCM43xx_SBF_MAC_ENABLED);
		bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON); /* dummy read */
		for (i = 10000; i; i--) {
			tmp = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON);
			if (tmp & BCM43xx_IRQ_MAC_SUSPENDED)
				goto out;
			udelay(1);
		}
		printkl(KERN_ERR PFX "MAC suspend failed\n");
	}
out:
	bcm->mac_suspended++;
}

static void bcm43xx_select_opmode(struct bcm43xx_private *bcm)
{
	u32 status;
	u16 value;

	status = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	/* Reset status to default STA mode */
	status &= ~BCM43xx_SBF_MODE_AP;
	status &= ~BCM43xx_SBF_MODE_MONITOR;
	status &= ~BCM43xx_SBF_MODE_PROMISC;
	status |= BCM43xx_SBF_MODE_NOTADHOC;

	if (bcm->interface.operating) {
		switch (bcm->interface.type) {
		case IEEE80211_IF_TYPE_AP:
			status |= BCM43xx_SBF_MODE_AP;
			break;
		case IEEE80211_IF_TYPE_IBSS:
			status &= ~BCM43xx_SBF_MODE_NOTADHOC;
			break;
		case IEEE80211_IF_TYPE_STA:
		case IEEE80211_IF_TYPE_MNTR:
		case IEEE80211_IF_TYPE_WDS:
			break;
		default:
			assert(0);
		}
	}
	if (bcm->interface.monitor) {
		status |= BCM43xx_SBF_MODE_MONITOR;
		status |= BCM43xx_SBF_MODE_PROMISC;
	}
	if (bcm->interface.promisc)
		status |= BCM43xx_SBF_MODE_PROMISC;

/* FIXME: Always enable promisc mode, until we get the MAC filters working correctly. */
status |= BCM43xx_SBF_MODE_PROMISC;

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, status);

	value = 0x0002;
	if ((status & BCM43xx_SBF_MODE_NOTADHOC) &&
	    !(status & BCM43xx_SBF_MODE_AP)) {
		if (bcm->ssb.chip_id == 0x4306 && bcm->ssb.chip_rev == 3)
			value = 0x0064;
		else
			value = 0x0032;
	}
	bcm43xx_write16(bcm->wlcore, 0x0612, value);
}

static void bcm43xx_rate_memory_write(struct bcm43xx_private *bcm,
				      u16 rate,
				      int is_ofdm)
{
	u16 offset;

	if (is_ofdm) {
		offset = 0x480;
		offset += (bcm43xx_plcp_get_ratecode_ofdm(rate) & 0x000F) * 2;
	} else {
		offset = 0x4C0;
		offset += (bcm43xx_plcp_get_ratecode_cck(rate) & 0x000F) * 2;
	}
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, offset + 0x20,
			    bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED, offset));
}

static void bcm43xx_rate_memory_init(struct bcm43xx_private *bcm)
{
	switch (bcm43xx_current_phy(bcm)->type) {
	case BCM43xx_PHYTYPE_A:
	case BCM43xx_PHYTYPE_G:
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_6MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_12MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_18MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_24MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_36MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_48MB, 1);
		bcm43xx_rate_memory_write(bcm, BCM43xx_OFDM_RATE_54MB, 1);
	case BCM43xx_PHYTYPE_B:
		bcm43xx_rate_memory_write(bcm, BCM43xx_CCK_RATE_1MB, 0);
		bcm43xx_rate_memory_write(bcm, BCM43xx_CCK_RATE_2MB, 0);
		bcm43xx_rate_memory_write(bcm, BCM43xx_CCK_RATE_5MB, 0);
		bcm43xx_rate_memory_write(bcm, BCM43xx_CCK_RATE_11MB, 0);
		break;
	default:
		assert(0);
	}
}

/* Set the TX-Antenna for management frames sent by firmware. */
static void bcm43xx_mgmtframe_txantenna(struct bcm43xx_private *bcm,
					int antenna)
{
	u16 ant = 0;
	u16 tmp;

	switch (antenna) {
	case BCM43xx_ANTENNA0:
		ant |= BCM43xx_TX4_PHY_ANT0;
		break;
	case BCM43xx_ANTENNA1:
		ant |= BCM43xx_TX4_PHY_ANT1;
		break;
	case BCM43xx_ANTENNA_AUTO:
		ant |= BCM43xx_TX4_PHY_ANTLAST;
		break;
	default:
		assert(0);
	}

	/* FIXME We also need to set the other flags of the PHY control field somewhere. */

	/* For Beacons */
	tmp = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				 BCM43xx_SHM_SH_BEACPHYCTL);
	tmp = (tmp & ~BCM43xx_TX4_PHY_ANT) | ant;
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_BEACPHYCTL, tmp);
	/* For ACK/CTS */
	tmp = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				 BCM43xx_SHM_SH_ACKCTSPHYCTL);
	tmp = (tmp & ~BCM43xx_TX4_PHY_ANT) | ant;
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_ACKCTSPHYCTL, tmp);
	/* For Probe Resposes */
	tmp = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				 BCM43xx_SHM_SH_PRPHYCTL);
	tmp = (tmp & ~BCM43xx_TX4_PHY_ANT) | ant;
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_PRPHYCTL, tmp);
}

/* This is the opposite of bcm43xx_chip_init() */
static void bcm43xx_chip_cleanup(struct bcm43xx_private *bcm)
{
	bcm43xx_radio_turn_off(bcm);
	if (!modparam_noleds)
		bcm43xx_leds_exit(bcm);
	bcm43xx_gpio_cleanup(bcm);
	bcm43xx_release_firmware(bcm, 0);
}

/* Initialize the chip
 * http://bcm-specs.sipsolutions.net/ChipInit
 */
static int bcm43xx_chip_init(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	int err, tmp;
	u32 value32;
	u16 value16;

	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
			BCM43xx_SBF_CORE_READY
			| BCM43xx_SBF_400);

	err = bcm43xx_request_firmware(bcm);
	if (err)
		goto out;
	err = bcm43xx_upload_microcode(bcm);
	if (err)
		goto err_release_fw;

	err = bcm43xx_gpio_init(bcm);
	if (err)
		goto err_release_fw;
	err = bcm43xx_upload_initvals(bcm);
	if (err)
		goto err_gpio_cleanup;
	bcm43xx_radio_turn_on(bcm);

	bcm43xx_write16(bcm->wlcore, 0x03E6, 0x0000);
	err = bcm43xx_phy_init(bcm);
	if (err)
		goto err_radio_off;

	/* Select initial Interference Mitigation. */
	tmp = phy->interfmode;
	phy->interfmode = BCM43xx_INTERFMODE_NONE;
	bcm43xx_radio_set_interference_mitigation(bcm, tmp);

	bcm43xx_set_rx_antenna(bcm, BCM43xx_ANTENNA_DEFAULT);
	bcm43xx_mgmtframe_txantenna(bcm, BCM43xx_ANTENNA_DEFAULT);

	if (phy->type == BCM43xx_PHYTYPE_B) {
		value16 = bcm43xx_read16(bcm->wlcore, 0x005E);
		value16 |= 0x0004;
		bcm43xx_write16(bcm->wlcore, 0x005E, value16);
	}
	bcm43xx_write32(bcm->wlcore, 0x0100, 0x01000000);
	if (bcm->wlcore->rev < 5)
		bcm43xx_write32(bcm->wlcore, 0x010C, 0x01000000);

	value32 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	value32 &= ~ BCM43xx_SBF_MODE_NOTADHOC;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, value32);
	value32 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	value32 |= BCM43xx_SBF_MODE_NOTADHOC;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, value32);

	value32 = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	value32 |= 0x100000;
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD, value32);

	if (bcm43xx_using_pio(bcm)) {
		bcm43xx_write32(bcm->wlcore, 0x0210, 0x00000100);
		bcm43xx_write32(bcm->wlcore, 0x0230, 0x00000100);
		bcm43xx_write32(bcm->wlcore, 0x0250, 0x00000100);
		bcm43xx_write32(bcm->wlcore, 0x0270, 0x00000100);
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0034, 0x0000);
	}

	/* Probe Response Timeout value */
	/* FIXME: Default to 0, has to be set by ioctl probably... :-/ */
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0074, 0x0000);

	/* Initially set the wireless operation mode. */
	bcm43xx_select_opmode(bcm);

	if (bcm->wlcore->rev < 3) {
		bcm43xx_write16(bcm->wlcore, 0x060E, 0x0000);
		bcm43xx_write16(bcm->wlcore, 0x0610, 0x8000);
		bcm43xx_write16(bcm->wlcore, 0x0604, 0x0000);
		bcm43xx_write16(bcm->wlcore, 0x0606, 0x0200);
	} else {
		bcm43xx_write32(bcm->wlcore, 0x0188, 0x80000000);
		bcm43xx_write32(bcm->wlcore, 0x018C, 0x02000000);
	}
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON, 0x00004000);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA0_IRQ_MASK, 0x0001DC00);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA1_IRQ_MASK, 0x0000DC00);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA2_IRQ_MASK, 0x0000DC00);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA3_IRQ_MASK, 0x0001DC00);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA4_IRQ_MASK, 0x0000DC00);
	bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_DMA5_IRQ_MASK, 0x0000DC00);

	value32 = bcm43xx_read32(bcm->wlcore, SSB_TMSLOW);
	value32 |= 0x00100000;
	bcm43xx_write32(bcm->wlcore, SSB_TMSLOW, value32);

	bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_POWERUP_DELAY,
			bcm43xx_pctl_powerup_delay(bcm));

	assert(err == 0);
	dprintk(KERN_INFO PFX "Chip initialized\n");
out:
	return err;

err_radio_off:
	bcm43xx_radio_turn_off(bcm);
err_gpio_cleanup:
	bcm43xx_gpio_cleanup(bcm);
err_release_fw:
	bcm43xx_release_firmware(bcm, 1);
	goto out;
}

static void bcm43xx_wireless_core_cleanup(struct bcm43xx_private *bcm)
{
	bcm43xx_chip_cleanup(bcm);
	bcm43xx_pio_free(bcm);
	bcm43xx_dma_free(bcm);

	bcm43xx_current_80211_priv(bcm)->initialized = 0;
}

/* http://bcm-specs.sipsolutions.net/80211Init */
static int bcm43xx_wireless_core_init(struct bcm43xx_private *bcm,
				      int active_wlcore)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	u32 ucodeflags;
	int err;
	u32 sbimconfiglow;
	u8 limit;

	assert(bcm->pcicore);
	if (bcm->pcicore->cc == SSB_CC_PCI &&
	    bcm->pcicore->rev <= 5) {
		sbimconfiglow = bcm43xx_read32(bcm->wlcore, SSB_IMCFGLO);
		sbimconfiglow &= ~SSB_IMCFGLO_REQTO;
		sbimconfiglow &= ~SSB_IMCFGLO_SERTO;
		if (bcm->bustype == BCM43xx_BUSTYPE_PCI)
			sbimconfiglow |= 0x32;
		else if (bcm->bustype == BCM43xx_BUSTYPE_SB)
			sbimconfiglow |= 0x53;
		else
			assert(0);
		bcm43xx_write32(bcm->wlcore, SSB_IMCFGLO, sbimconfiglow);
	}

	bcm43xx_phy_calibrate(bcm);
	err = bcm43xx_chip_init(bcm);
	if (err)
		goto out;

	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0016, bcm->wlcore->rev);
	ucodeflags = bcm43xx_shm_read32(bcm, BCM43xx_SHM_SHARED, BCM43xx_UCODEFLAGS_OFFSET);

	//TODO: rename "ucodeflags" to "hostflags"

	if (0 /*FIXME: which condition has to be used here? */)
		ucodeflags |= 0x00000010;

	if (phy->type == BCM43xx_PHYTYPE_G) {
		ucodeflags |= BCM43xx_UCODEFLAG_UNKBGPHY;
		if (phy->rev == 1)
			ucodeflags |= BCM43xx_UCODEFLAG_UNKGPHY;
		if (bcm->sprom.r1.boardflags_lo & BCM43xx_BFL_PACTRL)
			ucodeflags |= BCM43xx_UCODEFLAG_UNKPACTRL;
	} else if (phy->type == BCM43xx_PHYTYPE_B) {
		ucodeflags |= BCM43xx_UCODEFLAG_UNKBGPHY;
		if (phy->rev >= 2 && phy->radio_ver == 0x2050)
			ucodeflags &= ~BCM43xx_UCODEFLAG_UNKGPHY;
	}

	if (ucodeflags != bcm43xx_shm_read32(bcm, BCM43xx_SHM_SHARED,
					     BCM43xx_UCODEFLAGS_OFFSET)) {
		bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED,
				    BCM43xx_UCODEFLAGS_OFFSET, ucodeflags);
	}

	/* Short/Long Retry Limit.
	 * The retry-limit is a 4-bit counter. Enforce this to avoid overflowing
	 * the chip-internal counter.
	 */
	limit = limit_value(modparam_short_retry, 0, 0xF);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SCRATCH,
			    BCM43xx_SHM_SC_SRLIMIT, limit);
	limit = limit_value(modparam_long_retry, 0, 0xF);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SCRATCH,
			    BCM43xx_SHM_SC_LRLIMIT, limit);

	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_SFFBLIM, 3);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED,
			    BCM43xx_SHM_SH_LFFBLIM, 2);

	bcm43xx_rate_memory_init(bcm);

	/* Minimum Contention Window */
	if (phy->type == BCM43xx_PHYTYPE_B) {
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SCRATCH,
				    BCM43xx_SHM_SC_MINCONT, 0x1F);
	} else {
		bcm43xx_shm_write16(bcm, BCM43xx_SHM_SCRATCH,
				    BCM43xx_SHM_SC_MINCONT, 0xF);
	}
	/* Maximum Contention Window */
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SCRATCH,
			    BCM43xx_SHM_SC_MAXCONT, 0x3FF);

	bcm43xx_write_mac_bssid_templates(bcm);

	if (active_wlcore) {
		do {
			if (bcm43xx_using_pio(bcm))
				err = bcm43xx_pio_init(bcm);
			else
				err = bcm43xx_dma_init(bcm);
		} while (err == -EAGAIN);
		if (err)
			goto err_chip_cleanup;
	}
	bcm43xx_write16(bcm->wlcore, 0x0612, 0x0050);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0416, 0x0050);
	bcm43xx_shm_write16(bcm, BCM43xx_SHM_SHARED, 0x0414, 0x01F4);

	if (active_wlcore) {
		if (phy->initial_channel != 0xFF)
			bcm43xx_radio_selectchannel(bcm, phy->initial_channel, 0);
	}

	/* Don't enable MAC/IRQ here, as it will race with the IRQ handler.
	 * We enable it later.
	 */
	bcm43xx_current_80211_priv(bcm)->initialized = 1;
out:
	return err;

err_chip_cleanup:
	bcm43xx_chip_cleanup(bcm);
	goto out;
}

static void bcm43xx_periodic_every120sec(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);

	if (phy->type != BCM43xx_PHYTYPE_G || phy->rev < 2)
		return;

	bcm43xx_mac_suspend(bcm);
	bcm43xx_lo_g_measure(bcm);
	bcm43xx_mac_enable(bcm);
}

static void bcm43xx_periodic_every60sec(struct bcm43xx_private *bcm)
{
	bcm43xx_loctl_mark_all_unused(bcm);
	if (bcm->sprom.r1.boardflags_lo & BCM43xx_BFL_RSSI) {
		bcm43xx_mac_suspend(bcm);
		bcm43xx_calc_nrssi_slope(bcm);
		bcm43xx_mac_enable(bcm);
	}
}

static void bcm43xx_periodic_every30sec(struct bcm43xx_private *bcm)
{
	/* Update device statistics. */
	bcm43xx_calculate_link_quality(bcm);
}

static void bcm43xx_periodic_every15sec(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);

	if (phy->type == BCM43xx_PHYTYPE_G) {
		//TODO: update_aci_moving_average
		if (phy->aci_enable && phy->aci_wlan_automatic) {
			bcm43xx_mac_suspend(bcm);
			if (!phy->aci_enable && 1 /*TODO: not scanning? */) {
				if (0 /*TODO: bunch of conditions*/) {
					bcm43xx_radio_set_interference_mitigation(bcm,
										  BCM43xx_INTERFMODE_MANUALWLAN);
				}
			} else if (1/*TODO*/) {
				/*
				if ((aci_average > 1000) && !(bcm43xx_radio_aci_scan(bcm))) {
					bcm43xx_radio_set_interference_mitigation(bcm,
										  BCM43xx_INTERFMODE_NONE);
				}
				*/
			}
			bcm43xx_mac_enable(bcm);
		} else if (phy->interfmode == BCM43xx_INTERFMODE_NONWLAN &&
			   phy->rev == 1) {
			//TODO: implement rev1 workaround
		}
	}
	bcm43xx_phy_xmitpower(bcm); //FIXME: unless scanning?
	//TODO for APHY (temperature?)
}

static void do_periodic_work(struct bcm43xx_private *bcm)
{
	unsigned int state;

	state = bcm->periodic_state;
	if (state % 8 == 0)
		bcm43xx_periodic_every120sec(bcm);
	if (state % 4 == 0)
		bcm43xx_periodic_every60sec(bcm);
	if (state % 2 == 0)
		bcm43xx_periodic_every30sec(bcm);
	if (state % 1 == 0)
		bcm43xx_periodic_every15sec(bcm);
	bcm->periodic_state = state + 1;

	schedule_delayed_work(&bcm->periodic_work, HZ * 15);
}

/* Estimate a "Badness" value based on the periodic work
 * state-machine state. "Badness" is worse (bigger), if the
 * periodic work will take longer.
 */
static int estimate_periodic_work_badness(unsigned int state)
{
	int badness = 0;

	if (state % 8 == 0) /* every 120 sec */
		badness += 10;
	if (state % 4 == 0) /* every 60 sec */
		badness += 5;
	if (state % 2 == 0) /* every 30 sec */
		badness += 1;
	if (state % 1 == 0) /* every 15 sec */
		badness += 1;

#define BADNESS_LIMIT	4
	return badness;
}

static void bcm43xx_periodic_work_handler(void *d)
{
	struct bcm43xx_private *bcm = d;
	unsigned long flags;
	u32 savedirqs = 0;
	int badness;

	mutex_lock(&bcm->mutex);
	badness = estimate_periodic_work_badness(bcm->periodic_state);
	if (badness > BADNESS_LIMIT) {
		/* Periodic work will take a long time, so we want it to
		 * be preemtible.
		 */
		ieee80211_stop_queues(bcm->net_dev);
		spin_lock_irqsave(&bcm->irq_lock, flags);
		bcm43xx_mac_suspend(bcm);
		if (bcm43xx_using_pio(bcm))
			bcm43xx_pio_freeze_txqueues(bcm);
		savedirqs = bcm43xx_interrupt_disable(bcm->wlcore, BCM43xx_IRQ_ALL);
		spin_unlock_irqrestore(&bcm->irq_lock, flags);
		bcm43xx_synchronize_irq(bcm);
	} else {
		/* Periodic work should take short time, so we want low
		 * locking overhead.
		 */
		spin_lock_irqsave(&bcm->irq_lock, flags);
	}

	do_periodic_work(bcm);

	if (badness > BADNESS_LIMIT) {
		spin_lock_irqsave(&bcm->irq_lock, flags);
		tasklet_enable(&bcm->isr_tasklet);
		bcm43xx_interrupt_enable(bcm->wlcore, savedirqs);
		if (bcm43xx_using_pio(bcm))
			bcm43xx_pio_thaw_txqueues(bcm);
		bcm43xx_mac_enable(bcm);
		ieee80211_start_queues(bcm->net_dev);
	}
	mmiowb();
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	mutex_unlock(&bcm->mutex);
}

static void bcm43xx_periodic_tasks_delete(struct bcm43xx_private *bcm)
{
	cancel_rearming_delayed_work(&bcm->periodic_work);
}

static void bcm43xx_periodic_tasks_setup(struct bcm43xx_private *bcm)
{
	struct work_struct *work = &(bcm->periodic_work);

	assert(bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED);
	INIT_WORK(work, bcm43xx_periodic_work_handler, bcm);
	schedule_work(work);
}

static void bcm43xx_shutdown_all_wireless_cores(struct bcm43xx_private *bcm)
{
	int i;
	struct ssb_core *core;
	struct bcm43xx_corepriv_80211 *wlpriv;

	bcm43xx_set_status(bcm, BCM43xx_STAT_SHUTTINGDOWN);
	for (i = 0; i < bcm->nr_80211_available; i++) {
		core = bcm->wlcores[i];
		wlpriv = core->priv;
		if (!wlpriv->initialized)
			continue;
bcm->wlcore = core;
		if (core == bcm->wlcore) {
			bcm43xx_interrupt_disable(core, BCM43xx_IRQ_ALL);
			bcm43xx_read32(core, BCM43xx_MMIO_GEN_IRQ_REASON); /* dummy read */
		}
		bcm43xx_wireless_core_cleanup(bcm);
	}
	bcm->wlcore = NULL;
	free_irq(bcm->irq, bcm);
	bcm43xx_set_status(bcm, BCM43xx_STAT_UNINIT);
}

/* This is the opposite of bcm43xx_init_board() */
static void bcm43xx_free_board(struct bcm43xx_private *bcm)
{
	ssb_stop(&bcm->ssb);
	bcm43xx_sysfs_unregister(bcm);
	bcm43xx_periodic_tasks_delete(bcm);

	mutex_lock(&bcm->mutex);
	bcm43xx_shutdown_all_wireless_cores(bcm);
	bcm43xx_pctl_set_crystal(bcm, 0);
	mutex_unlock(&bcm->mutex);
}

/* Validate chip access
 * http://bcm-specs.sipsolutions.net/ValidateChipAccess */
static int bcm43xx_validate_chip(struct bcm43xx_private *bcm,
				 struct ssb_core *core)
{
	u32 value;
	u32 shm_backup;

bcm->wlcore = core;//FIXME
	shm_backup = bcm43xx_shm_read32(bcm, BCM43xx_SHM_SHARED, 0x0000);
	bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED, 0x0000, 0xAA5555AA);
	if (bcm43xx_shm_read32(bcm, BCM43xx_SHM_SHARED, 0x0000) != 0xAA5555AA)
		goto error;
	bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED, 0x0000, 0x55AAAA55);
	if (bcm43xx_shm_read32(bcm, BCM43xx_SHM_SHARED, 0x0000) != 0x55AAAA55)
		goto error;
	bcm43xx_shm_write32(bcm, BCM43xx_SHM_SHARED, 0x0000, shm_backup);

	value = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD);
	if ((value | 0x80000000) != 0x80000400)
		goto error;

	value = bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_GEN_IRQ_REASON);
	if (value != 0x00000000)
		goto error;

	return 0;
error:
	printk(KERN_ERR PFX "Failed to validate the chipaccess\n");
	return -ENODEV;
}

static void bcm43xx_init_struct_phy(struct bcm43xx_phy *phy)
{
	/* Initialize a "phy" structure. The structure is already
	 * zeroed out.
	 * This is called on insmod time to initialize members.
	 */
	phy->savedpctlreg = 0xFFFF;
	spin_lock_init(&phy->lock);
	phy->interfmode = BCM43xx_INTERFMODE_NONE;
	phy->channel = 0xFF;
	phy->initial_channel = 0xFF;
}

static int bcm43xx_probe_cores(struct bcm43xx_private *bcm)
{
	struct ssb *ssb = &bcm->ssb;
	int err;
	u16 chipid_fallback = 0;
	struct ssb_core *core;
	struct bcm43xx_corepriv_80211 *priv_80211;
	int i;

	static const struct ssb_nrcores_elem nrcores_fallback[] = {
		{ .chip_id_key = 0x5365, .nr_cores_value = 7, },
		{ .chip_id_key = 0x4306, .nr_cores_value = 6, },
		{ .chip_id_key = 0x4310, .nr_cores_value = 8, },
		{ .chip_id_key = 0x4307, .nr_cores_value = 5, },
		{ .chip_id_key = 0x4301, .nr_cores_value = 5, },
		{ .chip_id_key = 0x4402, .nr_cores_value = 3, },
		{ .chip_id_key = 0x4710, .nr_cores_value = 9, },
		{ .chip_id_key = 0x4610, .nr_cores_value = 9, },
		{ .chip_id_key = 0x4704, .nr_cores_value = 9, },
	};

	switch (bcm->ssb.pci_dev->device) {
	case 0x4301:
		chipid_fallback = 0x4301;
		break;
	case 0x4305 ... 0x4307:
		chipid_fallback = 0x4307;
		break;
	case 0x4402 ... 0x4403:
		chipid_fallback = 0x4402;
		break;
	case 0x4610 ... 0x4615:
		chipid_fallback = 0x4610;
		break;
	case 0x4710 ... 0x4715:
		chipid_fallback = 0x4710;
		break;
	case 0x4320 ... 0x4325:
		chipid_fallback = 0x4309;
		break;
	}
	err = ssb_probe_cores(ssb, chipid_fallback,
			      nrcores_fallback,
			      ARRAY_SIZE(nrcores_fallback));
	if (err)
		goto out;

	bcm->nr_80211_available = 0;
	bcm->wlcore = NULL;
	for (i = 0; i < ssb->nr_cores; i++) {
		core = &(ssb->cores[i]);

		switch (core->cc) {
		case SSB_CC_PCI:
		case SSB_CC_PCIE:
			if (bcm->pcicore) {
				printk(KERN_WARNING PFX "Multiple PCI cores found.\n");
				break;
			}
			bcm->pcicore = core;
			break;
		case SSB_CC_80211:
			if (bcm->nr_80211_available == BCM43xx_MAX_80211_CORES) {
				printk(KERN_WARNING PFX "More tham %d cores of "
							"type 802.11 found.\n",
				       BCM43xx_MAX_80211_CORES);
				break;
			}
			if (bcm->nr_80211_available == 1) {
				/* More than one 80211 core is only supported
				 * by special chips.
				 * There are chips with two 80211 cores, but with
				 * dangling pins on the second core. Be careful
				 * and ignore these cores here.
				 */
				if (bcm->ssb.pci_dev->device != 0x4324) {
					dprintk(KERN_INFO PFX "Ignoring additional 802.11 core.\n");
					break;
				}
			}

			bcm->wlcores[bcm->nr_80211_available] = core;
			priv_80211 = &(bcm->corepriv_80211[bcm->nr_80211_available]);
			bcm->nr_80211_available++;

			switch (core->rev) {
			case 2: case 4: case 5: case 6:
			case 7: case 9: case 10:
				break;
			default:
				printk(KERN_ERR PFX "Error: Unsupported 80211 core revision %u\n",
				       core->rev);
				err = -ENODEV;
				goto out;
			}
			core->priv = priv_80211;
			bcm43xx_init_struct_phy(&priv_80211->phy);
			break;
		case SSB_CC_CHIPCOMMON:
			if (bcm->chipcommoncore) {
				printk(KERN_WARNING PFX "Multiple CHIPCOMMON cores found.\n");
				break;
			}
			bcm->chipcommoncore = core;
			break;
		}
	}
	if (!bcm->wlcores[0]) {
		printk(KERN_ERR PFX "Error: No 80211 core found!\n");
		err = -ENODEV;
		goto out;
	}
out:
	return err;
}

static int bcm43xx_chipset_attach(struct bcm43xx_private *bcm)
{
	int err;
	u16 pci_status;

	err = bcm43xx_pctl_set_crystal(bcm, 1);
	if (err)
		goto out;
	bcm43xx_pci_read_config16(bcm, PCI_STATUS, &pci_status);
	bcm43xx_pci_write_config16(bcm, PCI_STATUS, pci_status & ~PCI_STATUS_SIG_TARGET_ABORT);

out:
	return err;
}

static void bcm43xx_chipset_detach(struct bcm43xx_private *bcm)
{
	bcm43xx_pctl_set_clock(bcm, BCM43xx_PCTL_CLK_SLOW);
	bcm43xx_pctl_set_crystal(bcm, 0);
}

static void bcm43xx_free_modes(struct bcm43xx_private *bcm)
{
	struct ieee80211_hw *ieee = bcm->ieee;
	int i;

	for (i = 0; i < ieee->num_modes; i++) {
		kfree(ieee->modes[i].channels);
		kfree(ieee->modes[i].rates);
	}
	kfree(ieee->modes);
	ieee->modes = NULL;
	ieee->num_modes = 0;
}

static int bcm43xx_append_mode(struct ieee80211_hw *ieee,
			       int mode_id,
			       int nr_channels,
			       const struct ieee80211_channel *channels,
			       int nr_rates,
			       const struct ieee80211_rate *rates,
			       int nr_rates2,
			       const struct ieee80211_rate *rates2)
{
	struct ieee80211_hw_modes *mode;
	int err = -ENOMEM;

	mode = &(ieee->modes[ieee->num_modes]);

	mode->mode = mode_id;
	mode->num_channels = nr_channels;
	mode->channels = kzalloc(sizeof(*channels) * nr_channels, GFP_KERNEL);
	if (!mode->channels)
		goto out;
	memcpy(mode->channels, channels, sizeof(*channels) * nr_channels);

	mode->num_rates = nr_rates;
	mode->rates = kzalloc(sizeof(*rates) * (nr_rates + nr_rates2),
			      GFP_KERNEL);
	if (!mode->rates)
		goto err_free_channels;
	memcpy(mode->rates, rates, sizeof(*rates) * nr_rates);
	if (nr_rates2) {
		mode->num_rates += nr_rates2;
		memcpy(mode->rates + nr_rates, rates2,
		       sizeof(*rates2) * nr_rates2);
	}

	ieee->num_modes++;
	err = 0;
out:
	return err;

err_free_channels:
	kfree(mode->channels);
	goto out;
}

static int bcm43xx_setup_modes(struct bcm43xx_private *bcm)
{
	int err = -ENOMEM;
	struct ieee80211_hw *ieee = bcm->ieee;
	struct ssb_core *core;
	struct bcm43xx_corepriv_80211 *wlpriv;
	int i, nr_modes;

	nr_modes = bcm->nr_80211_available;
	ieee->modes = kzalloc(sizeof(*(ieee->modes)) * nr_modes,
			      GFP_KERNEL);
	if (!ieee->modes)
		goto out;
	ieee->num_modes = 0;

	for (i = 0; i < bcm->nr_80211_available; i++) {
		core = bcm->wlcores[i];
		wlpriv = core->priv;

		switch (wlpriv->phy.type) {
		case BCM43xx_PHYTYPE_A:
			err = bcm43xx_append_mode(bcm->ieee, MODE_IEEE80211A,
						  ARRAY_SIZE(bcm43xx_a_chantable),
						  bcm43xx_a_chantable,
						  ARRAY_SIZE(bcm43xx_ofdm_ratetable),
						  bcm43xx_ofdm_ratetable,
						  0, NULL);
			break;
		case BCM43xx_PHYTYPE_B:
			err = bcm43xx_append_mode(bcm->ieee, MODE_IEEE80211B,
						  ARRAY_SIZE(bcm43xx_bg_chantable),
						  bcm43xx_bg_chantable,
						  ARRAY_SIZE(bcm43xx_cck_ratetable),
						  bcm43xx_cck_ratetable,
						  0, NULL);
			break;
		case BCM43xx_PHYTYPE_G:
			err = bcm43xx_append_mode(bcm->ieee, MODE_IEEE80211G,
						  ARRAY_SIZE(bcm43xx_bg_chantable),
						  bcm43xx_bg_chantable,
						  ARRAY_SIZE(bcm43xx_ofdm_ratetable),
						  bcm43xx_ofdm_ratetable,
						  ARRAY_SIZE(bcm43xx_cck_ratetable),
						  bcm43xx_cck_ratetable);
			break;
		default:
			err = 0;
			assert(0);
		}
		if (err)
			goto error;
	}
out:
	return err;
error:
	bcm43xx_free_modes(bcm);
	goto out;
}

static void bcm43xx_security_init(struct bcm43xx_private *bcm)
{
	bcm->max_nr_keys = (bcm->wlcore->rev >= 5) ? 58 : 20;
	assert(bcm->max_nr_keys <= ARRAY_SIZE(bcm->key));
	bcm->ktp = bcm43xx_shm_read16(bcm, BCM43xx_SHM_SHARED,
				      BCM43xx_SHM_SH_KTP);
	/* KTP is a word address, but we address SHM bytewise.
	 * So multiply by two.
	 */
	bcm->ktp *= 2;
	if (bcm->wlcore->rev >= 5) {
		/* Number of RCMTA address slots */
		bcm43xx_write16(bcm->wlcore, BCM43xx_MMIO_RCMTA_COUNT,
				bcm->max_nr_keys - 8);
	}
	bcm43xx_clear_keys(bcm);
}

static void prepare_phydata_for_init(struct bcm43xx_private *bcm,
				     struct bcm43xx_phy *phy)
{
	int i;

	memset(phy->minlowsig, 0xFF, sizeof(phy->minlowsig));
	memset(phy->minlowsigpos, 0, sizeof(phy->minlowsigpos));

	/* Flags */
	phy->calibrated = 0;
	phy->locked = 0;

	phy->aci_enable = 0;
	phy->aci_wlan_automatic = 0;
	phy->aci_hw_rssi = 0;

	if (phy->lo_control) {
		memset(phy->lo_control, 0, sizeof(*(phy->lo_control)));
		phy->lo_control->txctl2 = 0xFFFF;
	}
	memset(phy->loopback_gain, 0, sizeof(phy->loopback_gain));

	/* Set default attenuation values. */
	phy->bbatt = bcm43xx_default_baseband_attenuation(bcm);
	phy->rfatt = bcm43xx_default_radio_attenuation(bcm);
	phy->txctl1 = bcm43xx_default_txctl1(bcm);
	phy->txpwr_offset = 0;

	/* NRSSI */
	phy->nrssislope = 0;
	for (i = 0; i < ARRAY_SIZE(phy->nrssi); i++)
		phy->nrssi[i] = -1000;
	for (i = 0; i < ARRAY_SIZE(phy->nrssi_lt); i++)
		phy->nrssi_lt[i] = i;

	phy->lofcal = 0xFFFF;
	phy->initval = 0xFFFF;
}

static void prepare_priv_for_init(struct bcm43xx_private *bcm)
{
	int i;
	struct ssb_core *core;
	struct bcm43xx_corepriv_80211 *wlpriv;

	bcm43xx_set_status(bcm, BCM43xx_STAT_INITIALIZING);

	/* Flags */
	bcm->was_initialized = 0;
	bcm->reg124_set_0x4 = 0;

	/* Stats */
	memset(&bcm->stats, 0, sizeof(bcm->stats));

	/* Wireless core data */
	for (i = 0; i < bcm->nr_80211_available; i++) {
		core = bcm->wlcores[i];
		wlpriv = core->priv;
		assert(wlpriv == &(bcm->corepriv_80211[i]));

		prepare_phydata_for_init(bcm, &wlpriv->phy);
	}

	/* IRQ related flags */
	bcm->irq_reason = 0;
	memset(bcm->dma_reason, 0, sizeof(bcm->dma_reason));
	bcm->irq_savedstate = BCM43xx_IRQ_MASKTEMPLATE;

	bcm->mac_suspended = 1;

	/* Noise calculation context */
	memset(&bcm->noisecalc, 0, sizeof(bcm->noisecalc));

	/* Periodic work context */
	bcm->periodic_state = 0;
}

static int wireless_core_up(struct bcm43xx_private *bcm,
			    int active_wlcore)
{
	int err;

	if (!ssb_core_is_enabled(bcm->wlcore))
		bcm43xx_wireless_core_reset(bcm, 1);
	if (!active_wlcore)
		bcm43xx_wireless_core_mark_inactive(bcm);
	err = bcm43xx_wireless_core_init(bcm, active_wlcore);
	if (err)
		goto out;
	if (!active_wlcore)
		bcm43xx_radio_turn_off(bcm);
out:
	return err;
}

/* Select and enable the "to be used" wireless core.
 * Locking: bcm->mutex must be aquired before calling this.
 *          bcm->irq_lock must not be aquired.
 */
int bcm43xx_select_wireless_core(struct bcm43xx_private *bcm,
				 int phytype)
{
	int i, err;
	struct ssb_core *active_core = NULL;
	struct bcm43xx_corepriv_80211 *active_wlpriv = NULL;
	struct ssb_core *core;
	struct bcm43xx_corepriv_80211 *wlpriv;
	int adjust_active_sbtmstatelow = 0;

	might_sleep();

	if (phytype < 0) {
		/* If no phytype is requested, select the first core. */
		assert(bcm->nr_80211_available != 0);
		wlpriv = bcm->wlcores[0]->priv;
		phytype = wlpriv->phy.type;
	}
	/* Find the requested core. */
	for (i = 0; i < bcm->nr_80211_available; i++) {
		core = bcm->wlcores[i];
		wlpriv = core->priv;
		if (wlpriv->phy.type == phytype) {
			active_core = core;
			active_wlpriv = wlpriv;
			break;
		}
	}
	if (!active_core)
		return -ESRCH; /* No such PHYTYPE on this board. */

	/* Disable all network traffic. */
	ieee80211_stop_queues(bcm->net_dev);

	if (bcm->wlcore) {
		/* We already selected a wl core in the past.
		 * So first clean up everything.
		 */
		dprintk(KERN_INFO PFX "select_wireless_core: cleanup\n");
		bcm43xx_set_status(bcm, BCM43xx_STAT_INITIALIZED);
		err = bcm43xx_disable_interrupts_sync(bcm);
		assert(!err);
		tasklet_enable(&bcm->isr_tasklet);
		bcm43xx_shutdown_all_wireless_cores(bcm);
		/* Ok, everything down, continue to re-initialize. */
		bcm43xx_set_status(bcm, BCM43xx_STAT_INITIALIZING);
	}

bcm->wlcore = active_core;//FIXME
	/* Reset all data structures. */
	prepare_priv_for_init(bcm);
bcm->wlcore = NULL;

	err = bcm43xx_pctl_set_clock(bcm, BCM43xx_PCTL_CLK_FAST);
	if (err)
		goto error;

	/* Mark all unused cores "inactive". */
	for (i = 0; i < bcm->nr_80211_available; i++) {
		core = bcm->wlcores[i];
		wlpriv = core->priv;
bcm->wlcore = core;

		if (core == active_core)
			continue;
		err = wireless_core_up(bcm, 0);
		if (err) {
			dprintk(KERN_ERR PFX "core_up for inactive 802.11 core "
					     "failed (%d)\n", err);
			goto error;
		}
		adjust_active_sbtmstatelow = 1;
	}

bcm->wlcore = active_core;
	/* Now initialize the active 802.11 core. */
	if (adjust_active_sbtmstatelow &&
	    active_wlpriv->phy.type == BCM43xx_PHYTYPE_G) {
		u32 sbtmstatelow;

		sbtmstatelow = bcm43xx_read32(bcm->wlcore, SSB_TMSLOW);
		sbtmstatelow |= 0x20000000;
		bcm43xx_write32(bcm->wlcore, SSB_TMSLOW, sbtmstatelow);
	}
	err = wireless_core_up(bcm, 1);
	if (err) {
		dprintk(KERN_ERR PFX "core_up for active 802.11 core "
				     "failed (%d)\n", err);
		goto error;
	}
	err = bcm43xx_pctl_set_clock(bcm, BCM43xx_PCTL_CLK_DYNAMIC);
	if (err)
		goto error;

	bcm43xx_macfilter_clear(bcm, BCM43xx_MACFILTER_ASSOC);
	bcm43xx_macfilter_set(bcm, BCM43xx_MACFILTER_SELF, (u8 *)(bcm->net_dev->dev_addr));
	bcm43xx_security_init(bcm);
	bcm43xx_measure_channel_change_time(bcm);
	drain_txstatus_queue(bcm);
	ieee80211_update_hw(bcm->net_dev, bcm->ieee);
	ieee80211_start_queues(bcm->net_dev);

	/* Let's go! Be careful after enabling the IRQs.
	 * Don't switch cores, for example.
	 */
	bcm43xx_mac_enable(bcm);
	bcm43xx_set_status(bcm, BCM43xx_STAT_INITIALIZED);
	err = bcm43xx_initialize_irq(bcm);
	if (err)
		goto error;
	bcm43xx_interrupt_enable(bcm->wlcore, bcm->irq_savedstate);

	dprintk(KERN_INFO PFX "Selected 802.11 core (phytype %d)\n",
		active_wlpriv->phy.type);

	return 0;

error:
	bcm43xx_set_status(bcm, BCM43xx_STAT_UNINIT);
	bcm43xx_pctl_set_clock(bcm, BCM43xx_PCTL_CLK_SLOW);
	bcm->wlcore = NULL;
	return err;
}

static int bcm43xx_init_board(struct bcm43xx_private *bcm)
{
	int err;

	mutex_lock(&bcm->mutex);

	tasklet_enable(&bcm->isr_tasklet);
	err = bcm43xx_pctl_set_crystal(bcm, 1);
	if (err)
		goto err_tasklet;
	err = bcm43xx_pctl_init(bcm);
	if (err)
		goto err_crystal_off;
	err = bcm43xx_select_wireless_core(bcm, -1);
	if (err)
		goto err_crystal_off;
	err = bcm43xx_sysfs_register(bcm);
	if (err)
		goto err_wlshutdown;
	err = ssb_start(&bcm->ssb);
	if (err)
		goto err_sysfs_unreg;
	bcm43xx_periodic_tasks_setup(bcm);
out:
	mutex_unlock(&bcm->mutex);

	return err;

err_sysfs_unreg:
	bcm43xx_sysfs_unregister(bcm);
err_wlshutdown:
	bcm43xx_shutdown_all_wireless_cores(bcm);
err_crystal_off:
	bcm43xx_pctl_set_crystal(bcm, 0);
err_tasklet:
	tasklet_disable(&bcm->isr_tasklet);
	goto out;
}

static void bcm43xx_detach_board(struct bcm43xx_private *bcm)
{
	struct pci_dev *pci_dev = bcm->ssb.pci_dev;
	int i;

	bcm43xx_chipset_detach(bcm);
	ssb_exit(&bcm->ssb);
	/* Do _not_ access the chip, after it is detached. */
	pci_iounmap(pci_dev, bcm->ssb.mmio);
	pci_release_regions(pci_dev);
	pci_disable_device(pci_dev);

	/* Free allocated structures/fields */
	for (i = 0; i < BCM43xx_MAX_80211_CORES; i++) {
		kfree(bcm->corepriv_80211[i].phy.lo_control);
		if (bcm->corepriv_80211[i].phy.dyn_tssi_tbl)
			kfree(bcm->corepriv_80211[i].phy.tssi2dbm);
	}
	bcm43xx_free_modes(bcm);
}

static int bcm43xx_read_phy(struct bcm43xx_private *bcm)
{
	struct bcm43xx_phy *phy = bcm43xx_current_phy(bcm);
	u16 value;
	u8 phy_version;
	u8 phy_type;
	u8 phy_rev;
	int phy_rev_ok = 1;

	value = bcm43xx_read16(bcm->wlcore, BCM43xx_MMIO_PHY_VER);

	phy_version = (value & 0xF000) >> 12;
	phy_type = (value & 0x0F00) >> 8;
	phy_rev = (value & 0x000F);

	dprintk(KERN_INFO PFX "Detected PHY: Version: %x, Type %x, Revision %x\n",
		phy_version, phy_type, phy_rev);

	switch (phy_type) {
	case BCM43xx_PHYTYPE_A:
		if (phy_rev >= 4)
			phy_rev_ok = 0;
		break;
	case BCM43xx_PHYTYPE_B:
		if (phy_rev != 2 && phy_rev != 4 && phy_rev != 6 && phy_rev != 7)
			phy_rev_ok = 0;
		break;
	case BCM43xx_PHYTYPE_G:
		if (phy_rev > 8)
			phy_rev_ok = 0;
		break;
	default:
		printk(KERN_ERR PFX "Error: Unknown PHY Type %x\n",
		       phy_type);
		return -ENODEV;
	};
	if (!phy_rev_ok) {
		printk(KERN_WARNING PFX "Invalid PHY Revision %x\n",
		       phy_rev);
	}

	phy->version = phy_version;
	phy->type = phy_type;
	phy->rev = phy_rev;
	if ((phy_type == BCM43xx_PHYTYPE_B) || (phy_type == BCM43xx_PHYTYPE_G)) {
		phy->lo_control = kzalloc(sizeof(*(phy->lo_control)), GFP_KERNEL);
		if (!phy->lo_control)
			return -ENOMEM;
	}

	return 0;
}

static int bcm43xx_ssb_suspend(struct ssb *ssb)
{
	int err;
	struct bcm43xx_private *bcm = ssb_to_bcm43xx(ssb);

	ieee80211_stop_queues(bcm->net_dev);

	err = bcm43xx_net_stop(bcm->net_dev);
	if (!err)
		mutex_lock(&bcm->mutex);

	return err;
}

static int bcm43xx_ssb_resume(struct ssb *ssb)
{
	int err;
	struct bcm43xx_private *bcm = ssb_to_bcm43xx(ssb);

	mutex_unlock(&bcm->mutex);
	err = bcm43xx_net_open(bcm->net_dev);

	return err;
}

static int bcm43xx_attach_board(struct bcm43xx_private *bcm,
				struct pci_dev *pci_dev)
{
	struct net_device *net_dev = bcm->net_dev;
	int err;
	int i;
	u32 coremask;
	void __iomem *mmio;

	err = pci_enable_device(pci_dev);
	if (err) {
		printk(KERN_ERR PFX "pci_enable_device() failed\n");
		goto out;
	}
	err = pci_request_regions(pci_dev, KBUILD_MODNAME);
	if (err) {
		printk(KERN_ERR PFX "pci_request_regions() failed\n");
		goto err_pci_disable;
	}
	/* enable PCI bus-mastering */
	pci_set_master(pci_dev);
	mmio = pci_iomap(pci_dev, 0, ~0UL);
	if (!mmio) {
		printk(KERN_ERR PFX "pci_iomap() failed\n");
		err = -EIO;
		goto err_pci_release;
	}
	net_dev->base_addr = (unsigned long)mmio;

	err = ssb_init(&bcm->ssb, pci_dev, mmio,
		       bcm43xx_ssb_suspend,
		       bcm43xx_ssb_resume);
	if (err)
		goto err_iounmap;

	bcm43xx_pci_read_config16(bcm, PCI_SUBSYSTEM_VENDOR_ID,
	                          &bcm->board_vendor);
	bcm43xx_pci_read_config16(bcm, PCI_SUBSYSTEM_ID,
	                          &bcm->board_type);
	bcm43xx_pci_read_config16(bcm, PCI_REVISION_ID,
	                          &bcm->board_revision);

	err = bcm43xx_chipset_attach(bcm);
	if (err)
		goto err_ssb_exit;
	err = bcm43xx_pctl_init(bcm);
	if (err)
		goto err_chipset_detach;
	err = bcm43xx_probe_cores(bcm);
	if (err)
		goto err_chipset_detach;

	printk(KERN_INFO PFX "Broadcom %04X WLAN found\n", bcm->ssb.chip_id);

	/* Attach all IO cores to the backplane. */
	coremask = 0;
	for (i = 0; i < bcm->nr_80211_available; i++)
		coremask |= (1 << bcm->wlcores[i]->index);
	err = ssb_cores_connect(&bcm->ssb, coremask);
	if (err) {
		printk(KERN_ERR PFX "Could not connect cores\n");
		goto err_chipset_detach;
	}

	err = bcm43xx_sprom_extract(bcm);
	if (err)
		goto err_chipset_detach;
	err = bcm43xx_leds_init(bcm);
	if (err)
		goto err_chipset_detach;

	for (i = 0; i < bcm->nr_80211_available; i++) {
bcm->wlcore = bcm->wlcores[i];
		/* Enable the selected wireless core.
		 * Connect PHY only on the first core.
		 */
		bcm43xx_wireless_core_reset(bcm, (i == 0));

		err = bcm43xx_read_phy(bcm);
		if (err && (i == 0))
			goto err_80211_unwind;

		err = bcm43xx_read_radioinfo(bcm);
		if (err && (i == 0))
			goto err_80211_unwind;

		err = bcm43xx_validate_chip(bcm, bcm->wlcore);
		if (err && (i == 0))
			goto err_80211_unwind;

		bcm43xx_radio_turn_off(bcm);
		err = bcm43xx_phy_init_tssi2dbm_table(bcm);
		if (err)
			goto err_80211_unwind;
		bcm43xx_wireless_core_disable(bcm);
	}
	bcm43xx_pctl_set_crystal(bcm, 0);

	/* Set the MAC address in the networking subsystem */
	if (is_valid_ether_addr(bcm->sprom.r1.et1mac))
		memcpy(bcm->net_dev->dev_addr, bcm->sprom.r1.et1mac, 6);
	else
		memcpy(bcm->net_dev->dev_addr, bcm->sprom.r1.il0mac, 6);
	bcm43xx_setup_modes(bcm);

	assert(err == 0);
bcm->wlcore = NULL;
out:
	return err;

err_80211_unwind:
	for (i = 0; i < BCM43xx_MAX_80211_CORES; i++) {
		kfree(bcm->corepriv_80211[i].phy.lo_control);
		if (bcm->corepriv_80211[i].phy.dyn_tssi_tbl)
			kfree(bcm->corepriv_80211[i].phy.tssi2dbm);
	}
err_chipset_detach:
	bcm43xx_chipset_detach(bcm);
err_ssb_exit:
	ssb_exit(&bcm->ssb);
err_iounmap:
	pci_iounmap(pci_dev, mmio);
err_pci_release:
	pci_release_regions(pci_dev);
err_pci_disable:
	pci_disable_device(pci_dev);
	goto out;
}

/* hard_start_xmit() callback in struct ieee80211_device */
static int bcm43xx_net_hard_start_xmit(struct net_device *net_dev,
				       struct sk_buff *skb,
				       struct ieee80211_tx_control *ctl)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	int err = -ENODEV;
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (likely(bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED)) {
		if (bcm43xx_using_pio(bcm))
			err = bcm43xx_pio_tx(bcm, skb, ctl);
		else
			err = bcm43xx_dma_tx(bcm, skb, ctl);
	}
	spin_unlock_irqrestore(&bcm->irq_lock, flags);

	if (unlikely(err))
		return NETDEV_TX_BUSY;
	return NETDEV_TX_OK;
}

static int bcm43xx_net_reset(struct net_device *net_dev)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	bcm43xx_controller_restart(bcm, "IEEE reset");
	spin_unlock_irqrestore(&bcm->irq_lock, flags);

	return 0;
}

static int bcm43xx_net_config(struct net_device *net_dev,
			      struct ieee80211_conf *conf)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	struct bcm43xx_phy *phy;
	unsigned long flags;
	int new_phymode = -1;
	int antenna = -1;
	int err = 0;

	switch (conf->antenna_sel) {
	case 0: /* default/diversity */
		antenna = BCM43xx_ANTENNA_DEFAULT;
		break;
	case 1: /* Antenna 0 */
		antenna = BCM43xx_ANTENNA0;
		break;
	case 2: /* Antenna 1 */
		antenna = BCM43xx_ANTENNA1;
		break;
	default:
		assert(0);
	}


	mutex_lock(&bcm->mutex);
	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (bcm43xx_status(bcm) != BCM43xx_STAT_INITIALIZED)
		goto out_unlock;
	phy = bcm43xx_current_phy(bcm);

	/* Switch the PHY mode (if necessary). */
	switch (conf->phymode) {
	case MODE_IEEE80211A:
		new_phymode = BCM43xx_PHYTYPE_A;
		break;
	case MODE_IEEE80211B:
		new_phymode = BCM43xx_PHYTYPE_B;
		break;
	case MODE_IEEE80211G:
		new_phymode = BCM43xx_PHYTYPE_G;
		break;
	default:
		assert(0);
	}
	if (phy->type != new_phymode) {
		spin_unlock_irqrestore(&bcm->irq_lock, flags);
		bcm43xx_periodic_tasks_delete(bcm);
		err = bcm43xx_select_wireless_core(bcm, new_phymode);
		if (err)
			goto out_unlock_mutex;
		bcm43xx_periodic_tasks_setup(bcm);
		spin_lock_irqsave(&bcm->irq_lock, flags);
		phy = bcm43xx_current_phy(bcm);
	}

	/* Switch to the requested channel. */
	if (conf->channel_val != phy->channel)
		bcm43xx_radio_selectchannel(bcm, conf->channel_val, 0);

	/* Enable/Disable ShortSlot timing. */
	if (conf->short_slot_time != bcm->short_slot) {
		assert(phy->type == BCM43xx_PHYTYPE_G);
		if (conf->short_slot_time)
			bcm43xx_short_slot_timing_enable(bcm);
		else
			bcm43xx_short_slot_timing_disable(bcm);
	}

	/* Adjust the desired TX power level. */
	if (conf->power_level != 0) {
		phy->power_level = conf->power_level;
		bcm43xx_phy_xmitpower(bcm);
	}

	/* Hide/Show the SSID (AP mode only). */
	if (conf->ssid_hidden) {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
				bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				| BCM43xx_SBF_NO_SSID_BCAST);
	} else {
		bcm43xx_write32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD,
				bcm43xx_read32(bcm->wlcore, BCM43xx_MMIO_STATUS_BITFIELD)
				& ~BCM43xx_SBF_NO_SSID_BCAST);
	}

	/* Antennas for RX and management frame TX. */
	bcm43xx_mgmtframe_txantenna(bcm, antenna);
	bcm43xx_set_rx_antenna(bcm, antenna);

	/* Update templates for AP mode. */
	if (bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_AP))
		bcm43xx_set_beacon_int(bcm, conf->beacon_int);

out_unlock:
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
out_unlock_mutex:
	mutex_unlock(&bcm->mutex);

	return err;
}

static int bcm43xx_net_set_key(struct net_device *net_dev,
			       set_key_cmd cmd,
			       u8 *addr,
			       struct ieee80211_key_conf *key,
			       int aid)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;
	u8 algorithm;
	u8 index;
	int err = -EINVAL;
	int i;

	switch (key->alg) {
	case ALG_NONE:
	case ALG_NULL:
		algorithm = BCM43xx_SEC_ALGO_NONE;
		break;
	case ALG_WEP:
		if (key->keylen == 5)
			algorithm = BCM43xx_SEC_ALGO_WEP40;
		else
			algorithm = BCM43xx_SEC_ALGO_WEP104;
		break;
	case ALG_TKIP:
		algorithm = BCM43xx_SEC_ALGO_TKIP;
		break;
	case ALG_CCMP:
		algorithm = BCM43xx_SEC_ALGO_AES;
		break;
	default:
		assert(0);
		goto out;
	}

	index = (u8)(key->keyidx);
	if (index > 3)
		goto out;

	mutex_lock(&bcm->mutex);
	spin_lock_irqsave(&bcm->irq_lock, flags);

	if (bcm43xx_status(bcm) != BCM43xx_STAT_INITIALIZED) {
		err = -ENODEV;
		goto out_unlock;
	}
	if (bcm43xx_current_phy(bcm)->fw == BCM43xx_FW_3) {
		/* No support for HW-crypto with v3 firmware. */
		key->force_sw_encrypt = 1;
		err = 0;
		goto out_unlock;
	}

	switch (cmd) {
	case SET_KEY:

		if (algorithm == BCM43xx_SEC_ALGO_TKIP) {
			/* FIXME: No TKIP hardware encryption for now. */
			err = 0;
			key->force_sw_encrypt = 1;
			goto out_unlock;
		}

		if (is_broadcast_ether_addr(addr)) {
			/* addr is FF:FF:FF:FF:FF:FF for default keys */
			err = bcm43xx_default_key_write(bcm, index,
							algorithm, key);
		} else {
			err = bcm43xx_key_write(bcm, algorithm, key,
						addr);
		}
		if (err)
			goto out_unlock;
		if (algorithm == BCM43xx_SEC_ALGO_WEP40 ||
		    algorithm == BCM43xx_SEC_ALGO_WEP104) {
			bcm43xx_hf_write(bcm,
					 bcm43xx_hf_read(bcm) |
					 BCM43xx_HF_USEDEFKEYS);
		} else {
			bcm43xx_hf_write(bcm,
					 bcm43xx_hf_read(bcm) &
					 ~BCM43xx_HF_USEDEFKEYS);
		}
		key->force_sw_encrypt = 0;
		break;
	case DISABLE_KEY:
		if (is_broadcast_ether_addr(addr)) {
			err = key_write_common(bcm, index, 0, NULL, NULL);
		} else {
			static const u8 zero[6] = { 0 };

			for (i = 8; i < bcm->max_nr_keys; i++) {
				if (compare_ether_addr(bcm->key[i].address, addr) != 0)
					continue;
				err = key_write_common(bcm, i, 0, NULL, zero);
			}
		}
		break;
	case REMOVE_ALL_KEYS:
		bcm43xx_clear_keys(bcm);
		err = 0;
		break;
	case ENABLE_COMPRESSION:
	case DISABLE_COMPRESSION:
		err = 0;
		break;
	default:
		assert(0);
	}
out_unlock:
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	mutex_unlock(&bcm->mutex);
out:
	if (!err) {
		dprintk(KERN_DEBUG PFX "Using %s based encryption for keyidx: %d, "
			"mac: " MAC_FMT "\n",
			(key->force_sw_encrypt) ? "software" : "hardware",
			key->keyidx, MAC_ARG(addr));
	}
	return err;
}

static int bcm43xx_net_conf_tx(struct net_device *net_dev,
			       int queue,
			       const struct ieee80211_tx_queue_params *params)
{
	return 0;
}

static int bcm43xx_net_get_tx_stats(struct net_device *net_dev,
				    struct ieee80211_tx_queue_stats *stats)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;
	int err = -ENODEV;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (likely(bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED)) {
		if (bcm43xx_using_pio(bcm))
			bcm43xx_pio_get_tx_stats(bcm, stats);
		else
			bcm43xx_dma_get_tx_stats(bcm, stats);
		err = 0;
	}
	spin_unlock_irqrestore(&bcm->irq_lock, flags);

	return err;
}

static int bcm43xx_net_get_stats(struct net_device *net_dev,
				 struct ieee80211_low_level_stats *stats)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	memcpy(stats, &bcm->ieee_stats, sizeof(*stats));
	spin_unlock_irqrestore(&bcm->irq_lock, flags);

	return 0;
}

#ifdef CONFIG_NET_POLL_CONTROLLER
static void bcm43xx_net_poll_controller(struct net_device *net_dev)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	local_irq_save(flags);
	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED)
		bcm43xx_interrupt_handler(bcm->irq, bcm);
	local_irq_restore(flags);
}
#endif /* CONFIG_NET_POLL_CONTROLLER */

static int bcm43xx_net_open(struct net_device *net_dev)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);

	return bcm43xx_init_board(bcm);
}

static int bcm43xx_net_stop(struct net_device *net_dev)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	int err;

	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED) {
		err = bcm43xx_disable_interrupts_sync(bcm);
		assert(!err);
		bcm43xx_free_board(bcm);
	}
	flush_scheduled_work();

	return 0;
}

static int bcm43xx_add_interface(struct net_device *net_dev,
				 struct ieee80211_if_init_conf *conf)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;
	int err = -EOPNOTSUPP;

	mutex_lock(&bcm->mutex);
	spin_lock_irqsave(&bcm->irq_lock, flags);

	if (conf->type == IEEE80211_IF_TYPE_MNTR) {
		bcm->interface.monitor++;
	} else {
		if (bcm->interface.operating)
			goto out_unlock;
		bcm->interface.operating = 1;
		bcm->interface.if_id = conf->if_id;
		bcm->interface.mac_addr = conf->mac_addr;
		bcm->interface.type = conf->type;
	}
	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED) {
		bcm43xx_select_opmode(bcm);
		if (bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_AP))
			bcm43xx_refresh_templates(bcm, NULL);
	}
	err = 0;

	dprintk(KERN_INFO PFX "Virtual interface added "
			      "(type: 0x%08X, ID: %d, MAC: "
			      MAC_FMT ")\n",
		conf->type, conf->if_id,
		MAC_ARG(conf->mac_addr));

out_unlock:
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	mutex_unlock(&bcm->mutex);

	return err;
}

static void bcm43xx_remove_interface(struct net_device *net_dev,
				     struct ieee80211_if_init_conf *conf)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	mutex_lock(&bcm->mutex);
	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (conf->type == IEEE80211_IF_TYPE_MNTR) {
		bcm->interface.monitor--;
		assert(bcm->interface.monitor >= 0);
	} else
		bcm->interface.operating = 0;
	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED)
		bcm43xx_select_opmode(bcm);
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	mutex_unlock(&bcm->mutex);

	dprintk(KERN_INFO PFX "Virtual interface removed "
			      "(type: 0x%08X, ID: %d, MAC: "
			      MAC_FMT ")\n",
		conf->type, conf->if_id,
		MAC_ARG(conf->mac_addr));
}

static int bcm43xx_config_interface(struct net_device *net_dev,
				    int if_id,
				    struct ieee80211_if_conf *conf)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	mutex_lock(&bcm->mutex);
	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (conf->type != IEEE80211_IF_TYPE_MNTR) {
		assert(bcm->interface.if_id == if_id);
		bcm->interface.bssid = conf->bssid;
		if (bcm43xx_is_mode(bcm, IEEE80211_IF_TYPE_AP)) {
			assert(conf->type == IEEE80211_IF_TYPE_AP);
			bcm43xx_set_ssid(bcm, conf->ssid, conf->ssid_len);
			if (conf->beacon)
				bcm43xx_refresh_templates(bcm, conf->beacon);
		}
	}
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
	mutex_unlock(&bcm->mutex);

	return 0;
}

static void bcm43xx_set_multicast_list(struct net_device *net_dev,
				       unsigned short netflags,
				       int mc_count)
{
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	unsigned long flags;

	spin_lock_irqsave(&bcm->irq_lock, flags);
	if (bcm->interface.promisc != !!(netflags & IFF_PROMISC)) {
		bcm->interface.promisc = !!(netflags & IFF_PROMISC);
		if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED)
			bcm43xx_select_opmode(bcm);
	}
	spin_unlock_irqrestore(&bcm->irq_lock, flags);
}

/* Initialization of struct net_device, just after allocation. */
static void bcm43xx_netdev_setup(struct net_device *net_dev)
{
#ifdef CONFIG_NET_POLL_CONTROLLER
	net_dev->poll_controller = bcm43xx_net_poll_controller;
#endif
	SET_ETHTOOL_OPS(net_dev, &bcm43xx_ethtool_ops);
}

static int bcm43xx_init_private(struct bcm43xx_private *bcm,
				struct net_device *net_dev,
				struct pci_dev *pci_dev,
				struct ieee80211_hw *ieee)
{
	bcm->ieee = ieee;
	bcm->net_dev = net_dev;
	bcm->bad_frames_preempt = modparam_bad_frames_preempt;
	spin_lock_init(&bcm->irq_lock);
	spin_lock_init(&bcm->leds_lock);
	mutex_init(&bcm->mutex);
	tasklet_init(&bcm->isr_tasklet,
		     (void (*)(unsigned long))bcm43xx_interrupt_tasklet,
		     (unsigned long)bcm);
	tasklet_disable_nosync(&bcm->isr_tasklet);
	if (modparam_pio)
		bcm->__using_pio = 1;

	return 0;
}

static int __devinit bcm43xx_init_one(struct pci_dev *pdev,
				      const struct pci_device_id *ent)
{
	struct net_device *net_dev;
	struct bcm43xx_private *bcm;
	struct ieee80211_hw *ieee;
	int err = -ENOMEM;

#ifdef DEBUG_SINGLE_DEVICE_ONLY
	if (strcmp(pci_name(pdev), DEBUG_SINGLE_DEVICE_ONLY))
		return -ENODEV;
#endif

	ieee = kzalloc(sizeof(*ieee), GFP_KERNEL);
	if (!ieee)
		goto out;
	ieee->version = IEEE80211_VERSION;
	ieee->name = KBUILD_MODNAME;
	ieee->host_gen_beacon_template = 1;
	ieee->rx_includes_fcs = 0;
	ieee->monitor_during_oper = 1;
	ieee->maxssi = BCM43xx_RX_MAX_SSI;
	ieee->tx = bcm43xx_net_hard_start_xmit;
	ieee->open = bcm43xx_net_open;
	ieee->stop = bcm43xx_net_stop;
	ieee->add_interface = bcm43xx_add_interface;
	ieee->remove_interface = bcm43xx_remove_interface;
	ieee->reset = bcm43xx_net_reset;
	ieee->config = bcm43xx_net_config;
	ieee->config_interface = bcm43xx_config_interface;
	ieee->set_multicast_list = bcm43xx_set_multicast_list;
	ieee->set_key = bcm43xx_net_set_key;
	ieee->device_hides_wep = 1;
	ieee->get_stats = bcm43xx_net_get_stats;
	ieee->queues = 1;
	ieee->get_tx_stats = bcm43xx_net_get_tx_stats;
	ieee->conf_tx = bcm43xx_net_conf_tx;
	ieee->wep_include_iv = 1;

	net_dev = ieee80211_alloc_hw(sizeof(*bcm), bcm43xx_netdev_setup);
	if (!net_dev) {
		printk(KERN_ERR PFX
		       "could not allocate ieee80211 device %s\n",
		       pci_name(pdev));
		goto err_free_ieee;
	}
	/* initialize the bcm43xx_private struct */
	bcm = bcm43xx_priv(net_dev);
	memset(bcm, 0, sizeof(*bcm));
	err = bcm43xx_init_private(bcm, net_dev, pdev, ieee);
	if (err)
		goto err_free_netdev;

	err = bcm43xx_vstack_alloc(bcm, &bcm->genstack,
				   BCM43xx_GENSTACK_SIZE,
				   GFP_KERNEL);
	if (err)
		goto err_free_netdev;

	pci_set_drvdata(pdev, net_dev);
	SET_NETDEV_DEV(net_dev, &pdev->dev);

	err = bcm43xx_attach_board(bcm, pdev);
	if (err)
		goto err_free_vstack;
	err = ieee80211_register_hw(net_dev, ieee);
	if (err)
		goto err_detach_board;

	bcm43xx_debugfs_add_device(bcm);

	assert(err == 0);
out:
	return err;

err_detach_board:
	bcm43xx_detach_board(bcm);
err_free_vstack:
	bcm43xx_vstack_free(&bcm->genstack);
err_free_netdev:
	ieee80211_free_hw(net_dev);
err_free_ieee:
	kfree(ieee);
	goto out;
}

static void __devexit bcm43xx_remove_one(struct pci_dev *pdev)
{
	struct net_device *net_dev = pci_get_drvdata(pdev);
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	struct ieee80211_hw *ieee = bcm->ieee;

	bcm43xx_debugfs_remove_device(bcm);

	ieee80211_unregister_hw(net_dev);
	bcm43xx_detach_board(bcm);
	if (bcm->cached_beacon)
		kfree_skb(bcm->cached_beacon);
	bcm->cached_beacon = NULL;
	bcm43xx_vstack_free(&bcm->genstack);
	ieee80211_free_hw(net_dev);
	kfree(ieee);
}

/* Hard-reset the chip. Do not call this directly.
 * Use bcm43xx_controller_restart()
 */
static void bcm43xx_chip_reset(void *_bcm)
{
	struct bcm43xx_private *bcm = _bcm;
	struct bcm43xx_phy *phy;
	int err = -ENODEV;

	mutex_lock(&bcm->mutex);
	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED) {
		bcm43xx_periodic_tasks_delete(bcm);
		phy = bcm43xx_current_phy(bcm);
		err = bcm43xx_select_wireless_core(bcm, phy->type);
		if (!err)
			bcm43xx_periodic_tasks_setup(bcm);
	}
	mutex_unlock(&bcm->mutex);

	printk("%s" PFX "Controller restart%s\n",
	       (err == 0) ? KERN_INFO : KERN_ERR,
	       (err == 0) ? "ed" : " failed");
}

/* Hard-reset the chip.
 * This can be called from interrupt or process context.
 * bcm->irq_lock must be locked.
 */
void bcm43xx_controller_restart(struct bcm43xx_private *bcm, const char *reason)
{
	if (bcm43xx_status(bcm) != BCM43xx_STAT_INITIALIZED)
		return;
	printk(KERN_ERR PFX "Controller RESET (%s) ...\n", reason);
	INIT_WORK(&bcm->restart_work, bcm43xx_chip_reset, bcm);
	schedule_work(&bcm->restart_work);
}

#ifdef CONFIG_PM

static int bcm43xx_suspend(struct pci_dev *pdev, pm_message_t state)
{
	struct net_device *net_dev = pci_get_drvdata(pdev);
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	int err;

	dprintk(KERN_INFO PFX "Suspending...\n");

	ieee80211_stop_queues(bcm->net_dev);
	bcm->was_initialized = 0;
	if (bcm43xx_status(bcm) == BCM43xx_STAT_INITIALIZED) {
		bcm->was_initialized = 1;
		err = bcm43xx_disable_interrupts_sync(bcm);
		if (unlikely(err)) {
			dprintk(KERN_ERR PFX "Suspend failed.\n");
			return -EAGAIN;
		}
		bcm->firmware_norelease = 1;
		bcm43xx_free_board(bcm);
		bcm->firmware_norelease = 0;
	}
	bcm43xx_chipset_detach(bcm);

	pci_save_state(pdev);
	pci_disable_device(pdev);
	pci_set_power_state(pdev, pci_choose_state(pdev, state));

	dprintk(KERN_INFO PFX "Device suspended.\n");

	return 0;
}

static int bcm43xx_resume(struct pci_dev *pdev)
{
	struct net_device *net_dev = pci_get_drvdata(pdev);
	struct bcm43xx_private *bcm = bcm43xx_priv(net_dev);
	int err;

	dprintk(KERN_INFO PFX "Resuming...\n");

	pci_set_power_state(pdev, 0);
	err = pci_enable_device(pdev);
	if (err)
		return err;
	pci_restore_state(pdev);

	bcm43xx_chipset_attach(bcm);
	if (bcm->was_initialized)
		err = bcm43xx_init_board(bcm);
	if (err) {
		printk(KERN_ERR PFX "Resume failed!\n");
		return err;
	}
	ieee80211_start_queues(bcm->net_dev);

	dprintk(KERN_INFO PFX "Device resumed.\n");

	return 0;
}

#endif				/* CONFIG_PM */

static struct pci_driver bcm43xx_pci_driver = {
	.name = KBUILD_MODNAME,
	.id_table = bcm43xx_pci_tbl,
	.probe = bcm43xx_init_one,
	.remove = __devexit_p(bcm43xx_remove_one),
#ifdef CONFIG_PM
	.suspend = bcm43xx_suspend,
	.resume = bcm43xx_resume,
#endif				/* CONFIG_PM */
};

static int __init bcm43xx_init(void)
{
	bcm43xx_debugfs_init();
	return pci_register_driver(&bcm43xx_pci_driver);
}

static void __exit bcm43xx_exit(void)
{
	pci_unregister_driver(&bcm43xx_pci_driver);
	bcm43xx_debugfs_exit();
}

module_init(bcm43xx_init)
module_exit(bcm43xx_exit)
