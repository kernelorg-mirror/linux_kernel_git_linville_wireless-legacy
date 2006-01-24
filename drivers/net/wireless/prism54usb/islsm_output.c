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

#include <linux/netdevice.h>
#include <linux/skbuff.h>

#include "islsm_log.h"
#include "isl_sm.h"
#include "islsm_protocol.h"
#include "islsm_alloc.h"

static uint8_t stdrates[8] = { 8, 6, 4, 1, 0, 0, 0, 0 };
/* static void islsm_params_print(struct sm_tx_p *params); */

/*
 * Second reorganization : request = queue + lmac + skb
 */

static inline int
islsm_tx_skb(struct sk_buff *skb, uint32_t *addr)
{
	uint32_t lmac_addr;
	int err;
	/* use this trick everywhere if it works there */
	struct net_device *ndev = skb->dev;
	struct islsm *islsm = ISLSM_OF_NETDEV(ndev);

//      printk(KERN_CRIT "tx skb for device %s\n", ndev->name);

	/* allocate the lmac queue, then send the packet */
	/* the headroom is only actually
	   needed for the data frames */
	lmac_addr =
	    islsm_alloc(&islsm->memory, skb->len + ISLSM_80211_FW_HEADROOM);
	if (lmac_addr == 0)
		return -ENOMEM;

	/* store the lmac_addr in the frame itself */
	*addr = lmac_addr;
	lmac_addr += ISLSM_80211_FW_HEADROOM;
	err = islsm->isl_tx(ndev, skb, lmac_addr);

	if (err)
		islsm_free(&islsm->memory, lmac_addr);

	return err;
}

static inline int
islsm_make_prism_header_skb(struct sk_buff *skb, uint16_t type,
			    uint16_t reqtype, uint16_t flags)
{
	struct islsm_tx_control *islsm_txc;
	int len = skb->len;

	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL);
	islsm_txc = (struct islsm_tx_control *) skb_push(skb, SIZE_TX_CONTROL);
	/* we coerce a reply packet so as to free the lmac */
	//islsm_txc->id.magic1 = cpu_to_le16(type &
	//~ISLSM_IC_FLAG_FREE);
	islsm_txc->id.magic1 = cpu_to_le16(type);
	islsm_txc->id.length = cpu_to_le16(len);
	islsm_txc->type = cpu_to_le16(reqtype);
	islsm_txc->flags = cpu_to_le16(flags);

	if (((long) skb->data & 0x03)) {
		printk(KERN_CRIT "skb->data is not 32-bits aligned !");
		BUG();
	}

	return islsm_tx_skb(skb, &islsm_txc->req_id);
}

/* TX/RX/MODE packet */
static
    int
islsm_make_rx_filter_skb(struct net_device *netdev, struct sk_buff *skb,
			 uint16_t filter_type, uint8_t *bssid,
			 uint16_t magic2, uint32_t magic3,
			 uint16_t magic8, uint16_t magic9)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_tx_control_filter *txcf;
	unsigned int i;

	/* size should be okay */
	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL_FILTER);
	txcf =
	    (struct islsm_tx_control_filter *) skb_push(skb,
							SIZE_TX_CONTROL_FILTER);
	memset(txcf, 0, sizeof (*txcf));

	txcf->filter_type = cpu_to_le16(filter_type);
	txcf->rxhw = cpu_to_le16(islsm->smpar.rxhw);

	txcf->magic2 = cpu_to_le16(magic2);
	txcf->magic3 = cpu_to_le32(magic3);
	memcpy(txcf->rates, stdrates, sizeof (stdrates));
	txcf->rx_addr = cpu_to_le32(islsm->rxframe_mem_start);

	if (islsm->device_version == ISLSM_DEVICE_USB_VER1) {
		txcf->magic7 = cpu_to_le16(ISLSM_TX_CONTROL_FILTER_MAGIC7_VER1);
	} else if (islsm->device_version == ISLSM_DEVICE_USB_VER2) {
		txcf->magic7 = cpu_to_le16(ISLSM_TX_CONTROL_FILTER_MAGIC7_VER2);
	} else {
		/* PCI */
		txcf->magic7 = cpu_to_le16(ISLSM_TX_CONTROL_FILTER_MAGIC7_PCI);
	}

	txcf->magic8 = cpu_to_le16(magic8);
	txcf->magic9 = cpu_to_le16(magic9);

	/* my mac address  */
	memcpy(&txcf->destination[0], netdev->dev_addr, ETH_ALEN);

	/* the other mac address */
	for (i = 0; i < ETH_ALEN; i++)
		txcf->source[i] = bssid[i];

	/* what's next */
	return islsm_make_prism_header_skb(skb,
					   ISLSM_TX_CONTROL_NORESPONSE_ID,
					   ISLSM_TX_CONTROL_TYPE_FILTER_SET, 0);
}

/* Frequency change packet building */
/* common filling */
static inline void
fill_basic_channel(struct islsm *islsm,
		   struct islsm_tx_control_channel *tx_chan,
		   unsigned int chan, unsigned int freq)
{
	/* we normalized this */
	unsigned int array_index = chan;

	if (islsm->finfo6[array_index].freq != 0) {
		/* the information was present */
		tx_chan->freq = islsm->finfo6[array_index];
	} else {
		unsigned int i;
		/* fill with observed default value */
		islog(L_IOCTL, "channel with only partial information "
		      "in third array");
/*
  we could use the [0] as a repository for default values. for now
  tx_chan->freq = islsm->finfo6[0];
*/
#define L3_DEFAULT_VAL 0x8000U
		for (i = 0; i < 4; i++)
			tx_chan->freq.data[i] = cpu_to_le16(L3_DEFAULT_VAL);
		tx_chan->freq.freq = cpu_to_le16(freq);
	}

	/* This part remains to be understood ; i'm sure there are
	   better approximations  */
	tx_chan->nsettings = islsm->option4_nelems;
	// Soon, soon, this will be fully understood and gotten rid of
	tx_chan->unknown1 = 0x48;
	memcpy(tx_chan->l1data, islsm->finfo3[array_index].data,
	       sizeof (islsm->finfo3[array_index].data));
	tx_chan->l1data[3] = islsm->finfo3[array_index].data[3];
#undef L3_DEFAULT_VAL

	memcpy(tx_chan->str, &islsm->finfo4[array_index],
	       sizeof (islsm->finfo4[array_index]));
}

/* chan is the ieee channel number */
static
    int
islsm_make_tx_control_channel_skb(struct net_device *netdev,
				  struct sk_buff *skb, unsigned int chan,
				  unsigned int freq, uint16_t magic1,
				  uint16_t magic2)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_tx_control_channel *tx_chan = 0;
	size_t mysize;

	mysize =
	    islsm->device_version ==
	    ISLSM_DEVICE_USB_VER1 ? SIZE_TX_CONTROL_CHANNEL :
	    SIZE_TX_CONTROL_CHANNEL_VER2;

	BUG_ON(skb_headroom(skb) < mysize);
	tx_chan = (struct islsm_tx_control_channel *) skb_push(skb, mysize);

	memset(tx_chan, 0, sizeof (*tx_chan));

	tx_chan->magic1 = cpu_to_le16(magic1);
	tx_chan->magic2 = cpu_to_le16(magic2);

	/* version 2 devices do not seem to use this ; comment out as i
	 * don't understand what it means for now. I am under the
	 * impression that during active scan this is wrong. */
//      if (islsm_chan == 14 && magic1 == ISLSM_TX_CONTROL_CHANNEL_MAGIC1_SCAN)
//              tx_chan->magic1 |= cpu_to_le16(ISLSM_TX_CONTROL_CHANNEL_MAGIC1_SCAN_WRAP);

	fill_basic_channel(islsm, tx_chan, chan, freq);

	/* version 2 devices. This is here to emphasize the difference.
	   Of course it sits better in fill_basic_channel */
	if (islsm->device_version != ISLSM_DEVICE_USB_VER1) {
		struct islsm_tx_control_channel_ver2 *tx_chan2 = (struct islsm_tx_control_channel_ver2 *) tx_chan;	/* only 4 bytes longer */

		/* check that this is indeed it ! */
		/* Why did they change this ? */
		memcpy(&(tx_chan2->basic_packet.padding),
		       tx_chan2->basic_packet.l1data,
		       sizeof (tx_chan2->basic_packet.l1data));
		tx_chan2->padding = 0;
	}

	return islsm_make_prism_header_skb(skb,
					   ISLSM_TX_CONTROL_NORESPONSE_ID,
					   ISLSM_TX_CONTROL_TYPE_CHANNEL_CHANGE,
					   0);
}

static int __attribute__ ((unused))
islsm_make_control_led_skb(struct net_device *netdev, struct sk_buff *skb,
			   uint16_t mode, uint16_t perm_setting,
			   uint16_t temp_setting, uint16_t duration)
{
	struct islsm_tx_control_led *payload;

	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL_LED);
	payload =
	    (struct islsm_tx_control_led *) skb_push(skb, SIZE_TX_CONTROL_LED);

	payload->mode = cpu_to_le16(mode);
	payload->led_setting_temporary = cpu_to_le16(temp_setting);
	payload->led_setting_permanent = cpu_to_le16(perm_setting);
	payload->temporary_setting_duration = cpu_to_le16(duration);

	return islsm_make_prism_header_skb(skb,
					   ISLSM_TX_CONTROL_NORESPONSE_ID,
					   ISLSM_TX_CONTROL_TYPE_LED, 0);
}

static
    int
islsm_make_freequeue_skb(struct net_device *netdev, struct sk_buff *skb,
			 uint32_t lmac_addr)
{
	struct islsm_tx_control_freequeue *payload;

	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL_FREEQUEUE);
	payload =
	    (struct islsm_tx_control_freequeue *) skb_push(skb,
							   SIZE_TX_CONTROL_FREEQUEUE);
	payload->queue = cpu_to_le32(lmac_addr);

	return islsm_make_prism_header_skb(skb,
					   ISLSM_TX_CONTROL_NORESPONSE_ID,
					   ISLSM_TX_CONTROL_TYPE_FREEQUEUE, 0);
}

static int
islsm_make_readback_skb(struct net_device *netdev, struct sk_buff *skb,
			unsigned offset, unsigned length)
{
	struct islsm_control_eeprom *payload;
	int err;

	FN_ENTER;

	BUG_ON(skb_headroom(skb) < SIZE_CONTROL_EEPROM + length);
	payload =
	    (struct islsm_control_eeprom *) skb_push(skb,
						     SIZE_CONTROL_EEPROM +
						     length);

	// no need for this memset
	//memset(payload, 0, SIZE_CONTROL_EEPROM + length);
	payload->offset = cpu_to_le16(offset);
	payload->len = cpu_to_le16(length);

	err = islsm_make_prism_header_skb(skb,
					  ISLSM_ID_EEPROM_READBACK,
					  ISLSM_TX_CONTROL_TYPE_EEPROM_READBACK,
					  0);

	FN_EXIT1(err);
	return err;
}

/* send packet, higly suboptimal version, and API will change.  I'd
   really like to be able to ask the upper layers to send a skb with a
   minimal headroom in it... */

static int
islsm_make_tx_datapkt_skb(struct net_device *netdev, struct sk_buff *skb,
			  unsigned short padding, struct sm_tx_p *txp)
{
	// will need to lookup rate & al
	struct islsm_tx_control_allocdata *txd;
	struct islsm_tx_control *islsm_txc;
	size_t datalen = skb->len;

	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL_ALLOCDATA + padding);
	txd =
	    (struct islsm_tx_control_allocdata *) skb_push(skb,
							   SIZE_TX_CONTROL_ALLOCDATA
							   + padding);
	memset(txd, 0, SIZE_TX_CONTROL_ALLOCDATA);

	/* The fact that the length embeds the full header or not is
	 * certainly specified in magic1 (so that we parse with no
	 * backtrack) : find out how. See also examples on input */
	txd->frame_type = cpu_to_le32(txp->frame_type);

	txd->magic4 = cpu_to_le32(txp->magic4);
	txd->magic5 = cpu_to_le32(txp->magic5);

	memcpy(txd->rateset, txp->rateset, 8);
	txd->frame_align[0] = padding;

	BUG_ON(skb_headroom(skb) < SIZE_TX_CONTROL);
	islsm_txc = (struct islsm_tx_control *) skb_push(skb, SIZE_TX_CONTROL);
	islsm_txc->id.magic1 = cpu_to_le16(txp->id_magic1);
	islsm_txc->id.length = cpu_to_le16(datalen);
	islsm_txc->type = cpu_to_le16(txp->req_type);
	islsm_txc->flags = cpu_to_le16(txp->flags);

	return islsm_tx_skb(skb, &islsm_txc->req_id);
}

/* functions for actual sending */
static inline struct sk_buff *
islsm_skb_alloc(struct islsm *islsm, size_t headroom)
{
	struct net_device *ndev = islsm->netdev;
	/* FIXME : in monitor mode for rx packets, we should allocate
	 * enough header room for the monitor header, avoiding a
	 * copy */
	/* Check ! : should be atomic allocation in tx path and
	 * non-atomic in rx path */
	struct sk_buff *skb =
	    dev_alloc_skb(ISLSM_MAX_FRAME_SIZE + ISLSM_ALIGN_SPACE);
	headroom += islsm->device_tx_header_space;
	/* realign buffer */
	if (skb) {
		// This naturally makes sure that the beginning of the
		// frame will be 32-bits aligned
		skb_push(skb, skb_headroom(skb));
		skb_trim(skb, 0);
		skb_reserve(skb, headroom);
	}
	/* initialize some fields */
	skb->dev = ndev;
	//printk(KERN_CRIT "allocated skb for device %s\n", ndev->name);
	return skb;
}

static int
islsm_config_readback(struct net_device *netdev,
		      unsigned offset, unsigned length)
{
	struct sk_buff *mgmt_packet;
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	int err;

	FN_ENTER;

	mgmt_packet = islsm_skb_alloc(islsm, FULL_CONTROL_EEPROM + length);
	if (!mgmt_packet)
		return -ENOMEM;
	/* TODO :
	 * The pipe used for readback should be dynamically allocated */
	err = islsm_make_readback_skb(netdev, mgmt_packet, offset, length);

	FN_EXIT1(err);
	return err;
}

int
islsm_set_filter(struct net_device *netdev,
		 uint16_t filter_type, uint8_t *bssid,
		 uint16_t magic2, uint32_t magic3,
		 uint16_t magic8, uint16_t magic9)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *filter_packet;

	filter_packet = islsm_skb_alloc(islsm, FULL_TX_CONTROL_FILTER);
	if (!filter_packet)
		return -ENOMEM;

	// FIXME : what does an error entail in the madwifi stack ?
	return islsm_make_rx_filter_skb(netdev, filter_packet, filter_type,
					bssid, magic2, magic3, magic8, magic9);
}

int
islsm_stats_readback(struct net_device *netdev)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *stats_packet;

	stats_packet =
	    islsm_skb_alloc(islsm, SIZE_TX_CONTROL + ISLSM_SIZE_STATS);
	if (!stats_packet)
		return -ENOMEM;

	/* leave room for the device to write */
	skb_push(stats_packet, ISLSM_SIZE_STATS);
	return islsm_make_prism_header_skb(stats_packet,
					   ISLSM_ID_EEPROM_READBACK,
					   ISLSM_TX_CONTROL_TYPE_STAT_READBACK,
					   0);
}

int
islsm_freq_change(struct net_device *netdev,
		  uint16_t channel, uint16_t freq,
		  uint16_t magic1, uint16_t magic2)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *channel_packet;
	size_t mysize;

	mysize =
	    islsm->device_version ==
	    ISLSM_DEVICE_USB_VER1 ? FULL_TX_CONTROL_CHANNEL :
	    FULL_TX_CONTROL_CHANNEL_VER2;

	channel_packet = islsm_skb_alloc(islsm, mysize);

	if (!channel_packet)
		return -ENOMEM;

	return islsm_make_tx_control_channel_skb(netdev, channel_packet,
						 channel, freq, magic1, magic2);
}

int
islsm_data_tx(struct net_device *netdev, unsigned short padding,
	      struct sm_tx_p *txp, struct sk_buff *skb)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	int err = 0;
	int my_padding = 0;

	/* FIXME : properly handle realignment issues
	   FIXME : is there a way to ask the upper layers for a minimal
	   headroom ? */

	/* condition this to some debug flag */
//      islsm_params_print(txp);

	if (!skb->dev) {
		printk(KERN_CRIT "skb->dev is nil, replacing\n");
	} else if (skb->dev != netdev) {
		printk(KERN_CRIT "skb->dev != netdev, replacing\n");
	}

	skb->dev = netdev;

	/* at this step we can also make use of the padding to realign
	   beginning of the packet to a multiple of 32 bits */

	islog(L_DEBUG, "data length %i, padding %i\n", skb->len, padding);
	my_padding =
	    ((((uint32_t) skb->data) % 4) + 4 -
	     (FULL_TX_CONTROL_ALLOCDATA % 4)) % 4;
	my_padding = (my_padding == 0) ? 4 : my_padding;
	islog(L_DEBUG, "my computed padding is %i, real %i\n", my_padding,
	      padding);

	/* now use my padding instead of theirs */
	padding = my_padding;

	if (skb_headroom(skb) <
	    FULL_TX_CONTROL_ALLOCDATA + TX_MAX_PADDING +
	    islsm->device_tx_header_space) {
		/* This should not be triggered now that we set hard_header_len */
		islog(L_DEBUG, "tx skb: headroom too small\n");
		err =
		    skb_cow(skb,
			    FULL_TX_CONTROL_ALLOCDATA + padding +
			    islsm->device_tx_header_space);
		if (err) {
			islog(L_DEBUG, "dropped tx skb do to error on cow\n");
			goto bad;
		}
	}

	/* If the txqueue if full, then we should return an error, so
	 * that the skb is freed, and free the lmac tx queue */
	return islsm_make_tx_datapkt_skb(netdev, skb, padding, txp);

      bad:
	dev_kfree_skb(skb);
	/* seems we have no right to return != 0 */
	return 0;
}

int
islsm_empty_queue(struct net_device *netdev, uint8_t queue_id)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *free_packet;
	free_packet = islsm_skb_alloc(islsm, FULL_TX_CONTROL_FREEQUEUE);
	return islsm_make_freequeue_skb(netdev, free_packet, queue_id);
}

/* transmit a ping frame to the device -- freemac-testing purpose */
int
islsm_ping_device(struct net_device *netdev, unsigned length) 
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *ping_packet;
	char *payload;
	ping_packet = islsm_skb_alloc(islsm, SIZE_TX_CONTROL + length);
	/* fill in the payload */
	payload = (char *) skb_push(ping_packet, length);
	memset(payload,0x69,length);
	return islsm_make_prism_header_skb(ping_packet, ISLSM_ID_EEPROM_READBACK,
					   ISLSM_TX_CONTROL_TYPE_PING, 0);
}
EXPORT_SYMBOL(islsm_ping_device);

/* transmits a raw frame to the device */
int
islsm_outofband_msg(struct net_device *netdev, void *buf, size_t size)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct sk_buff *skb = islsm_skb_alloc(islsm, 0);
	uint32_t lmac_addr;
	int err;

	if (!skb)
		return -ENOMEM;

	memcpy(skb->data, buf, size);
	skb_put(skb, size);
	lmac_addr = islsm_alloc(&islsm->memory, skb->len);

	if (!lmac_addr)
		return -ENOMEM;

	err = islsm->isl_tx(netdev, skb, lmac_addr);

	if (err)
		islsm_free(&islsm->memory, lmac_addr);

	return err;
}

static void
timeout_complete(unsigned long data)
{
	struct islsm *islsm = (struct islsm *) data;
	islsm->wait_flag = -ETIMEDOUT;
	islog(L_DEBUG, "timeout waiting");
	complete(&islsm->dev_init_comp);
	return;
}

int
islsm_wait_timeout(struct islsm *islsm, unsigned int delay)
{
	struct timer_list timer;

	init_timer(&timer);
	timer.expires = jiffies + delay;
	timer.data = (unsigned long) (islsm);
	timer.function = timeout_complete;

	islsm->wait_flag = 0;

	add_timer(&timer);
	wait_for_completion(&islsm->dev_init_comp);
	del_timer_sync(&timer);

	return islsm->wait_flag;
}

EXPORT_SYMBOL(islsm_wait_timeout);

/* this function reads back the serial eeprom contents via the feature
 * built in intersil firmwares
 */

int
islsm_eeprom_readback(struct net_device *netdev)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	int i, len;

	FN_ENTER;

	/* This allocate 8K, the size of the eeprom */

	islsm->mgmt_frame = kmalloc(ISLSM_MGMT_MEM_SIZE, GFP_KERNEL);
	if (!islsm->mgmt_frame) {
		FN_EXIT1(-ENOMEM);
		return -ENOMEM;
	}

	i = ISLSM_MGMT_MEM_SIZE;

	/* Each iteration will trigger a pipe response */
	/* We got a problem here, Olivier's computer is too fast ! --
	 * either we wait for the block to be returned, or we allocate
	 * other pipes to make the requests */
	while (i > 0) {
		len = i > ISLSM_INIT_BLOCK ? ISLSM_INIT_BLOCK : i;
		islsm_config_readback(netdev, ISLSM_MGMT_MEM_SIZE - i, len);
		if (islsm->err)
			break;
		/* TODO : (after correct rx queuing mechanism) try to do
		 * those things concurrently by allocating different
		 * lmac addresses */
		/* Wait for the device's response before returning :
		 * we reuse the dev_init_comp semaphore */
		if ((islsm->err = islsm_wait_timeout(islsm, 2 * HZ)))
			break;

		i -= ISLSM_INIT_BLOCK;
	}

	FN_EXIT1(islsm->err);
	return islsm->err;
}

static void __attribute__ ((unused))
islsm_params_print(struct sm_tx_p *params)
{
#define PRINT_FIELD(name,type) printk(# name " is %" # type "\n", params->name )
	PRINT_FIELD(ack_timer, i);
	PRINT_FIELD(id_magic1, i);
	PRINT_FIELD(req_type, i);
	PRINT_FIELD(flags, i);
//      PRINT_FIELD(rateset[8],i);
	PRINT_FIELD(magic4, i);
	PRINT_FIELD(magic5, i);
	PRINT_FIELD(frame_type, i);
}

/* fill default protocol values */
void
islsm_params_init(struct net_device *netdev)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
#define FILL_TXP(txp,ack,id,r_type,w_flags,m4,m5,f_type) \
	{ \
	(txp)->ack_timer = ack; \
	(txp)->id_magic1 = id; \
	(txp)->req_type = r_type; \
	(txp)->flags = w_flags; \
	(txp)->magic4 = m4; \
	(txp)->magic5 = m5; \
	(txp)->frame_type = f_type; }

	/* sending of data packets */
	FILL_TXP(&(islsm->smpar.data),
		 ISLSM_ACK_TIMER, ISLSM_TX_DATA_ID,
		 ISLSM_TX_CONTROL_TYPE_DATAACK, ISLSM_TX_CONTROL_FLAGS_ACK,
		 ISLSM_TX_FRAME_MAGIC4_MGMT, ISLSM_TX_FRAME_MAGIC5_MGMT,
		 ISLSM_FRAME_DATA);

	/* sending of probe packets */
	FILL_TXP(&(islsm->smpar.probe),
		 0, ISLSM_TX_MGMT_ID,
		 ISLSM_TX_CONTROL_TYPE_DATANOACK,
		 ISLSM_TX_CONTROL_FLAGS_NOACK, 0, 0, ISLSM_FRAME_PROBE);

	/* sending of beacon packets */
	FILL_TXP(&(islsm->smpar.beacon),
		 0, ISLSM_TX_BEACON_ID,
		 0, ISLSM_TX_CONTROL_FLAGS_NOACK, 0, 0, ISLSM_FRAME_BEACON);

	/* generic mgmt frame */
	FILL_TXP(&(islsm->smpar.mgmt),
		 ISLSM_ACK_TIMER, ISLSM_TX_MGMT_ID,
		 ISLSM_TX_CONTROL_TYPE_DATAACK, ISLSM_TX_CONTROL_FLAGS_ACK,
		 ISLSM_TX_FRAME_MAGIC4_MGMT, ISLSM_TX_FRAME_MAGIC5_MGMT,
		 ISLSM_FRAME_MGMT);

	/* other values ? */

#undef FILL_TXP
}
