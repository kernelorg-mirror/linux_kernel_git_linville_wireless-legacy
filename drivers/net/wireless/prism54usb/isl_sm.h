/*
  Copyright 2004, 2005 Jean-Baptiste Note

  This file is part of prism54usb.

  prism54usb is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  prism54usb is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with prism54usb; if not, write to the Free Software Foundation,
  Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA

*/

#ifndef _HAVE_ISL_SM_H_
#define _HAVE_ISL_SM_H_

#include <linux/netdevice.h>
#include <linux/wireless.h>
#include <linux/list.h>

#ifdef MADWIFI
#include <linux/version.h>
#include "net80211/if_media.h"
#include "net80211/ieee80211_var.h"
#else
#include <net/ieee80211softmac.h>
#define PCIUART 1
#endif				/* MADWIFI */

#include "islsm_protocol.h"
#include "islsm_alloc.h"
#include "islsm_uart.h"

#include "islsm_smioctl.h"	/* Just for  #define ISLSM_FW_NAME_LEN 33 */

struct tx_queue {
	uint8_t                 id;	/* one of 06, 07, 08, 09 : are there more ? */
	/* cleanup once we realize only skb is actually needed */
	void                   *ptr;	/* pointer to some data structure needed (urb, skb...) */

	/* the usb id of the packet sent. This allows
	 * tracking of what tx_queue is freed by a
	 * struct islsm_control_queueemptied packet
	 */
	/* stored in "raw" device format */
	uint32_t                usb_id;

	/* skb transmitted in the queue */
	struct sk_buff         *skb;
	/* clear up this mess, netdev should be present in skb */
	struct net_device      *netdev;
	/* timer for the queue */
	struct timer_list       tx_timer;
};

/* enum islsm_versions { */
/* 	ISLSM_DEVICE_USB_VER1 = 0, */
/* 	ISLSM_DEVICE_USB_VER2, */
/* 	ISLSM_DEVICE_PCI_VER1, */
/* }; */

enum islsm_state {
	/* in this state we just received the plug event */
	ISLSM_PROBE = 0,
	/* communication bridge is ok (usb, pci) */
	ISLSM_BRIDGE_OK,
	/* rom is ok -- the uart protocol is ok */
	ISLSM_ROM_OK,
	/* firmware is being uploaded */
	ISLSM_FW_UPLOAD,
	/* freemac has been uploaded and is ok */
	ISLSM_FREEMAC,
	/* softmac has been uploaded and is ok */
	ISLSM_SOFTMAC,
};

struct islsm {

	/* intersil-firmware specific state machine
	 * variables
	 */

	/* islsm instances management */
	unsigned                minor;
	unsigned                islsm_state;

	struct list_head        instances_list;

	/* state variables */
	/* lmac queues array */
	struct tx_queue         tx_queues[ISLSM_NR_TX_QUEUES];
	int                     err;

	/* lmac allocator */
	uint32_t                frame_mem_start;
	uint32_t                frame_mem_end;
	/* specialized */
	/* space at the beginning for control frames */
	uint32_t                txframe_mem_start;
	uint32_t                txframe_mem_end;
	uint32_t                rxframe_mem_start;
	mem_descr_t             memory;

	/* firmware name */
	char                    firmware_name[ISLSM_FW_NAME_LEN + 1];

	/* reserve this much space ahead of the skb for the needs of the
	   hardware tx queues */
	size_t                  device_tx_header_space;
	/* sm_tx_header_space to be added */
	/* sm_rx_header_space to be added (for monitor mode) */

	enum islsm_versions     device_version;
	/* signalled when particular states in the configuration have
	   been reached : init interrupt, then mgmt readback end */
	struct completion       dev_init_comp;
	int                     wait_flag;

	struct sm_p             smpar;

	/* number of rates defined in the readback */
	uint8_t                 option4_nelems;

	uint8_t                *mgmt_frame;
#ifdef MADWIFI
	islsm_freq_struct1_t    finfo3[IEEE80211_CHAN_MAX];
	islsm_freq_substruct2_t finfo4[IEEE80211_CHAN_MAX][ISLSM_CHANNEL_DEFS];
	islsm_freq_struct3_t    finfo6[IEEE80211_CHAN_MAX];
#else				/* MADWIFI */
	islsm_freq_struct1_t    finfo3[ISLSM_NR_CHANNELS + 1];
	islsm_freq_substruct2_t finfo4[ISLSM_NR_CHANNELS +
				       1][ISLSM_CHANNEL_DEFS];
	islsm_freq_struct3_t    finfo6[ISLSM_NR_CHANNELS + 1];
#endif
	unsigned int		last_chan;

#ifdef MADWIFI
	struct ieee80211com     sc_ic;
	struct ieee80211_beacon_offsets islsm_boff;
	int                     (*ieee80211_newstate) (struct ieee80211com *,
						       enum ieee80211_state,
						       int);
	struct timer_list       scan_ch;	/* AP scan timer */
#endif				/* MADWIFI */

//      struct timer_list       stats_update;
	struct net_device_stats statistics;
#ifdef CONFIG_NET_WIRELESS
	struct iw_statistics    iwstatistics;
#endif				/* CONFIG_NET_WIRELESS */

	/* device-specific state machine and callbacks
	   We handle three types of devices :
	   - usb first generation
	   - usb second generation
	   - pci devices
	   These hooks are in no mean set in stone; they are here for
	   experimentation and will give way to a cleaner approach once
	   we have a general picture of how things work.
	 */

	/* boots the device */
	int                     (*isl_boot) (struct net_device *);
	int                     (*isl_stop) (struct net_device *);
	/* transmits the data in the skb to the lmac */
	int                     (*isl_tx) (struct net_device *,
					   struct sk_buff *, u32);

	/* device operations */
	int                     (*isl_romboot) (struct islsm *);
	int                     (*isl_load_fw) (struct islsm *);

	/* uart structure and callbacks */
#ifdef PCIUART
	uart_instance_t         uart;
	void                    (*uart_prot_init) (struct islsm *);
	void                    (*uart_cts) (struct islsm *);
	void                    (*uart_prot_exit) (struct islsm *);
#endif				/* PCIUART */

	/* low-level stuff */
	/* read and write from the pci side */
	uint32_t                (*isl_read_pcireg) (struct islsm *,
						    uint32_t address);
	void                    (*isl_write_pcireg) (struct islsm *,
						     uint32_t value,
						     uint32_t address);
	uint32_t                (*isl_read_devmem) (struct islsm *,
						    uint32_t address);
	void                    (*isl_write_devmem) (struct islsm *,
						     uint32_t value,
						     uint32_t address);

	/*
	 * It should not be needed as we can fetch it with an offsetof
	 * macro. But this is safer in case allocations ever get out-of-line.
	 */
	struct net_device      *netdev;
#ifndef MADWIFI
	struct ieee80211_device *ieee;
	struct ieee80211_softmac *softmac;
#endif

   	/* This is the structure below us, filled with p54u or islpci
	 * device reference */
	/* This must be the last item so that it points to the data
	 * allocated beyond this structure by alloc_islsm */
	u8 priv[0];
};

/*
 * These functions are modelled after the netdev and ieee80211 ones.
 * The train of structs for softmac:
 *  [netdev][ieee80211][ieee80211softmac][islsm][p54u]
 */

#ifdef MADWIFI
#define NETDEV_OF_ISLSM(device) ((device)->netdev)
#define ISLSM_OF_NETDEV(device) ((struct islsm *) netdev_priv(device))
#define SET_NETDEV(device,netdevice)  ((device)->netdev = (netdevice))
extern inline void *islsm_priv(struct net_device *dev) {
	return ((struct islsm *)netdev_priv(dev))->priv;
}

#else
#define NETDEV_OF_ISLSM(device) ((device)->netdev)
#define ISLSM_OF_NETDEV(device) ((struct islsm *) ieee80211softmac_priv(device))
static inline void *islsm_priv(struct net_device *dev) {
	return ((struct islsm *)ieee80211softmac_priv(dev))->priv;
}

#endif /* MADWIFI */

struct net_device *alloc_islsm(int sizeof_priv);
void free_islsm(struct net_device *dev);
int register_islsm(struct net_device *netdev);
void unregister_islsm(struct net_device *netdev);

extern int              islsm_wait_timeout(struct islsm *islsm,
					   unsigned int delay);

/* now the helper functions, for sending packets */
int                     islsm_outofband_msg(struct net_device *netdev,
					    void *buf, unsigned int size);

int                     islsm_stats_readback(struct net_device *netdev);

void                    islsm_make_control_led(struct net_device *netdev,
					       char *buf, uint16_t mode,
					       uint16_t perm_setting,
					       uint16_t temp_setting,
					       uint16_t duration);

void                    islsm_make_freequeue(struct net_device *netdev,
					     char *buf, uint8_t queue_id);

int                     islsm_set_filter(struct net_device *netdev,
					 uint16_t filter_type,
					 uint8_t *bssid, uint16_t magic2,
					 uint32_t magic3, uint16_t magic8,
					 uint16_t magic9);

int                     islsm_freq_change(struct net_device *netdev,
					  uint16_t channel, uint16_t freq,
					  uint16_t magic1, uint16_t magic2);

int                     islsm_data_tx(struct net_device *netdev,
				      unsigned short padding,
				      struct sm_tx_p *txp, struct sk_buff *skb);

int                     islsm_eeprom_readback(struct net_device *netdev);

int                     islsm_ping_device(struct net_device *netdev, unsigned length);

/* now the helper functions, for receiving packets */
void                    islsm_data_input(struct net_device *netdev,
					 struct sk_buff *skb);
void                    islsm_bootup_input(struct net_device *netdev,
					   struct sk_buff *skb);
void                    islsm_parse_eeprom(struct net_device *netdev);

/* lmac management */
int                     islsm_parse_firmware(struct net_device *netdev,
					     void *data, unsigned int len);

/* protocol settings */
void                    islsm_params_init(struct net_device *netdev);

int			islsm_chan_to_freq(unsigned int chan);
unsigned int		islsm_freq_to_chan(int freq);

#endif				/* _HAVE_ISL_SM_H_ */
