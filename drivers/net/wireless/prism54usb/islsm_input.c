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

#include "isl_sm.h"
#include "islsm_protocol.h"

#include <linux/netdevice.h>

#ifdef MADWIFI
#include <linux/version.h>
#include "net80211/if_media.h"
#include "net80211/ieee80211_var.h"
#include "wlan-monitor.h"
#else
#include <linux/etherdevice.h>
#endif				/* MADWIFI */

#include "islsm_log.h"

#ifdef MADWIFI
#define DRV_NAME "islsm"
#else
#include "islusb_dev.h"
#endif

static unsigned int islsm_ref_to_chan(unsigned int ref);
static void islsm_data_debug(struct net_device *netdev, void *_data, int len);
static void islsm_to_stats(struct ieee80211_rx_stats *st,
    struct islsm_rx_packet_header *data_head, int len);
static void islsm_input_fault(struct net_device *netdev, struct sk_buff *skb);

#define N_KNOWN_RATES 12	/* Actually MAX_RATES_LENGTH, but firmware's. */
static unsigned char islsm_rate_table[N_KNOWN_RATES] = {
	IEEE80211_CCK_RATE_1MB,
	IEEE80211_CCK_RATE_2MB,
	IEEE80211_CCK_RATE_5MB,
	IEEE80211_CCK_RATE_11MB,
	IEEE80211_OFDM_RATE_6MB,
	IEEE80211_OFDM_RATE_9MB,
	IEEE80211_OFDM_RATE_12MB,
	IEEE80211_OFDM_RATE_18MB,
	IEEE80211_OFDM_RATE_24MB,
	IEEE80211_OFDM_RATE_36MB,
	IEEE80211_OFDM_RATE_48MB,
	IEEE80211_OFDM_RATE_54MB,
};

/*
 * Data packet input functions
 */

#ifdef MADWIFI
# define ISLSM_IS_MODE_MONITOR(islsm) \
	((islsm)->sc_ic.ic_opmode == IEEE80211_M_MONITOR)
#else
# define ISLSM_IS_MODE_MONITOR(islsm) \
	((islsm)->ieee->iw_mode == IW_MODE_MONITOR)
#endif

static void
input_data_frame(struct net_device *netdev, struct sk_buff *skb)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_rx_packet_header *data_head =
	    (struct islsm_rx_packet_header *) (skb->data);
	unsigned int trim_length;
#ifdef MADWIFI
	struct ieee80211com *ic = &islsm->sc_ic;
	struct ieee80211_node *ni;
#else
	struct ieee80211_rx_stats stats;	/* XXX On stack?! */
	struct ieee80211_hdr_3addr *hdr3;
	unsigned short frame_ctl;
#endif				/* MADWIFI */
	/* we keep this information and put it in the avc header,
	   where it will be meaningless, but there we'll be able
	   to see it in ethereal */
	uint16_t magic1;
	uint16_t unknown1;
	uint16_t unknown2;

	FN_ENTER;

	magic1 = le16_to_cpu(((struct islsm_id *) (skb->data))->magic1);
	unknown1 = le16_to_cpu(data_head->unknown1);
	unknown2 = le16_to_cpu(data_head->unknown2);

	/* problem : I don't know how to report the FCS in monitor
	 * mode ! */
	trim_length = le16_to_cpu(((struct islsm_id *) skb->data)->length);
	skb_pull(skb, SIZE_RX_HEADER);
	skb_trim(skb, trim_length);
	/* strip FCS. Needed for madwifi. How to deal with it in
	 * monitor mode ? */
	skb_trim(skb, skb->len - 4);

	/* catch monitor mode */
	if (ISLSM_IS_MODE_MONITOR(islsm)) {
#ifdef MADWIFI
#if 1
		struct avs_80211_1_header *avs;
		struct sk_buff **skb_ref = &skb;
		/* time scale is at 1MHZ. maybe there's a fractional part */
		uint32_t clock = le32_to_cpu(data_head->timestamp);
		uint16_t freq = le16_to_cpu(data_head->freq);
		uint8_t rssi = data_head->signal_strength;
		uint8_t rate = data_head->rate;

		/* should print unknown fields in header */
		//islsm_data_debug(netdev,data_head,SIZE_RX_HEADER + 8);

		if (skb_headroom(skb) < sizeof (struct avs_80211_1_header)) {
			struct sk_buff *newskb = skb_copy_expand(skb,
								 sizeof
								 (struct
								  avs_80211_1_header),
								 0,
								 GFP_ATOMIC);
			if (newskb) {
				dev_kfree_skb_irq(skb);
				*skb_ref = newskb;
			} else {
				islog(L_DEBUG, "dropped skb in monitor mode\n");
				return;
			}
			/* This behavior is not very subtile... */
		}

		/* make room for the new header and fill it. */
		avs = (struct avs_80211_1_header *) skb_push(*skb_ref,
							     sizeof (struct
								     avs_80211_1_header));

		avs->version = cpu_to_be32(P80211CAPTURE_VERSION);
		avs->length = cpu_to_be32(sizeof (struct avs_80211_1_header));
		avs->mactime = cpu_to_be64((u64) clock);
		avs->hosttime = cpu_to_be64(jiffies);
		avs->phytype = cpu_to_be32(6);	/* OFDM: 6 for (g), 8 for (a) */
		avs->channel = cpu_to_be32(islsm_ref_to_chan(freq));
		avs->datarate = cpu_to_be32(islsm_rate_table[rate % 12] * 5);	/* units = hundreds of kbits/s. Convert to this. */
		/* Warning : those are given a bogus meaning for the time being ! */
		avs->antenna = cpu_to_be32((uint32_t) unknown2);	/* unknown */
		avs->priority = cpu_to_be32((uint32_t) magic1);	/* unknown */
		avs->ssi_type = cpu_to_be32(3);	/* 2: dBm, 3: raw RSSI */
		avs->ssi_signal = cpu_to_be32(rssi);	/* why put & 0x7f here ? what does the upper bit mean in original prism54 code ? */
		avs->ssi_noise = cpu_to_be32(0);
		avs->preamble = cpu_to_be32(0);	/*unknown */
		avs->encoding = cpu_to_be32(0);	/*unknown */
#endif				/* 1 */
		(*skb_ref)->dev = netdev;
		(*skb_ref)->protocol = htons(ETH_P_80211_RAW);
		(*skb_ref)->mac.raw = (*skb_ref)->data;
		(*skb_ref)->pkt_type = PACKET_OTHERHOST;
		(*skb_ref)->ip_summed = CHECKSUM_NONE;

		netif_rx(*skb_ref);
#else
		islsm_to_stats(&stats, data_head, skb->len);
		if (!ieee80211_rx(islsm->ieee, skb, &stats)) {
			/* printk floods XXX */
			printk(KERN_ERR DRV_NAME ": ieee80211_rx() failed\n");
			dev_kfree_skb(skb);
		}

#endif /* MADWIFI */
		FN_EXIT0;
		return;
	}

	/*
	 * print magic ; Remove packets with bad FCS
	 */
	islog(L_DEBUG, "receive packet with "
	      "magic %i, unknown1 %i, unknown2 %i\n", magic1, unknown1,
	      unknown2);
	if (!(magic1 & ISLSM_ID_FCS_OK)) {
		islog(L_DEBUG, "packet with bad FCS\n");
		/* should be dropped. For now, we keep it, as long as
		   we're not sure */
	}
#ifdef MADWIFI
#define	IS_CTL(wh) \
	((wh->i_fc[0] & IEEE80211_FC0_TYPE_MASK) == IEEE80211_FC0_TYPE_CTL)
	/*
	 * From this point on we assume the frame is at least
	 * as large as ieee80211_frame_min; verify that.
	 */
	if (skb->len < IEEE80211_MIN_LEN) {
		islog(L_DEBUG, "short packet %d\n", skb->len);
		dev_kfree_skb(skb);
		return;
	}

	skb->protocol = ETH_P_CONTROL;	/* XXX */

	/*
	 * Locate the node for sender, track state, and then
	 * pass the (referenced) node up to the 802.11 layer
	 * for its use.
	 * TODO : use a cache.
	 * TODO : test ad-hoc / master mode with this.
	 */

	ni = ieee80211_find_rxnode(ic,
				   (struct ieee80211_frame_min *) skb->data);

	/*
	 * Track rx rssi and do any rx antenna management.
	 */

	/*
	 * Send frame up for processing.
	 */

	ieee80211_input(ic, skb, ni,
			data_head->signal_strength,
			le32_to_cpu(data_head->timestamp));

	/*
	 * Reclaim node reference.
	 */
	ieee80211_free_node(ni);

#undef IS_CTL
#else				/* MADWIFI */

	if (skb->len < IEEE80211_HLEN) {
		dev_kfree_skb(skb);
		goto drop;
	}

	isl_dump_bytes(skb->data, 16); /* P3 */

	switch (islsm->ieee->iw_mode) {
	case IW_MODE_ADHOC:
		hdr3 = (struct ieee80211_hdr_3addr *) skb->data;

		frame_ctl = le16_to_cpu(hdr3->frame_ctl);
		if (WLAN_FC_GET_TYPE(frame_ctl) != IEEE80211_FTYPE_DATA) {
			dev_kfree_skb(skb);
			goto drop;
		}

		if (compare_ether_addr(hdr3->addr3, islsm->ieee->bssid) != 0) {
			dev_kfree_skb(skb);
			goto drop;
		}

		if (compare_ether_addr(hdr3->addr1, netdev->dev_addr) == 0 ||
		    is_broadcast_ether_addr(hdr3->addr1) ||
		    is_multicast_ether_addr(hdr3->addr1))
		{
			islsm_to_stats(&stats, data_head, skb->len);
			if (!ieee80211_rx(islsm->ieee, skb, &stats)) {
				/* printk floods XXX */
				printk(KERN_ERR DRV_NAME ": ieee80211_rx() failed\n");
				dev_kfree_skb(skb);
			}
		}
		break;

	default:
		dev_kfree_skb(skb);
	}

 drop: /* go here for FN_EXIT0 */
#endif				/* MADWIFI */
	FN_EXIT0;
	return;
}

static
    void
islsm_input_stats(struct net_device *netdev, struct sk_buff *skb)
{
#if ISL_DEBUG
	struct islsm_control_stats *stats =
	    (struct islsm_control_stats *) skb->data;
	islog
	    (L_DEBUG,
	     "stats report : rx_pkt %i, %i, %i, %i, %i, %i, time %i, %i, noise %i\n",
	     le32_to_cpu(stats->rx_pkt), le32_to_cpu(stats->stat1),
	     le32_to_cpu(stats->stat2), le32_to_cpu(stats->stat3),
	     le32_to_cpu(stats->stat4), le32_to_cpu(stats->stat5),
	     le32_to_cpu(stats->timestamp), le32_to_cpu(stats->stat6),
	     le32_to_cpu(stats->noise));
#endif /* ISL_DEBUG */
	dev_kfree_skb(skb);
	return;
}

static void
islsm_to_stats(struct ieee80211_rx_stats *st,
    struct islsm_rx_packet_header *data_head, int len)
{
	unsigned short freq = le16_to_cpu(data_head->freq);
	unsigned int rate = data_head->rate;

	memset(st, 0, sizeof(struct ieee80211_rx_stats));
	st->mac_time = le32_to_cpu(data_head->timestamp);
	st->rssi = data_head->signal_strength;
	if (rate < N_KNOWN_RATES)
		st->rate = islsm_rate_table[rate];
	st->received_channel = islsm_ref_to_chan(freq);
	st->mask =
	    IEEE80211_STATMASK_SIGNAL |
	    IEEE80211_STATMASK_RSSI |
	    IEEE80211_STATMASK_RATE;
	st->freq = IEEE80211_24GHZ_BAND;
	st->len = len;
}

static
    void
islsm_input_txack(struct net_device *netdev, struct sk_buff *skb,
		  uint32_t lmac_addr)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
#if ISL_DEBUG
	struct islsm_control_queueemptied *free =
	    (struct islsm_control_queueemptied *) skb->data;
	islog(L_DEBUG,
	      "tx ack : status %x, ack strength %x, sequence %04x, %x\n",
	      free->status, le16_to_cpu(free->ack_strength),
	      free->sequence, free->unknown);
#endif /* ISL_DEBUG */
	/* if ok, then free. This should be conditioned by
	   something (some flags) */
	islsm_free(&islsm->memory, lmac_addr);
	islsm_data_debug(netdev, skb->data, skb->len);
	dev_kfree_skb(skb);
	return;
}

static
    void
islsm_input_freqdone(struct net_device *netdev, struct sk_buff *skb)
{
#if ISL_DEBUG
	struct islsm_control_freqchange *freq =
	    (struct islsm_control_freqchange *) skb->data;
	islog(L_DEBUG, "frequency sucessfully set to %i MHz\n",
	      le16_to_cpu(freq->frequency));
#endif /* ISL_DEBUG */
	dev_kfree_skb(skb);
}

/* first pass only copies the buffer */
static
    void
input_eeprom_frame(struct net_device *netdev, struct sk_buff *skb)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_control_eeprom *txe =
	    (struct islsm_control_eeprom *) skb->data;

	/* the copy buffer must be allocated */
	BUG_ON(islsm->mgmt_frame == 0);
	BUG_ON(le16_to_cpu(txe->offset) + le16_to_cpu(txe->len) >
	       ISLSM_MGMT_MEM_SIZE);

	/* signal we saw this frame */
	complete(&islsm->dev_init_comp);

	memcpy(&islsm->mgmt_frame[le16_to_cpu(txe->offset)],
	       &txe->data[0], le16_to_cpu(txe->len));

	dev_kfree_skb(skb);
	return;
}

/* second level input function (along with data_input at top) */

static void
islsm_input_islheader(struct net_device *netdev, struct sk_buff *skb)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_tx_control *rx = (struct islsm_tx_control *) skb->data;
	unsigned int trim_length = le16_to_cpu(rx->id.length);
	unsigned int type = le16_to_cpu(rx->type);
	uint8_t flags = le16_to_cpu(rx->id.magic1 & 0xff);
	uint32_t lmac_addr = rx->req_id;

	skb_pull(skb, SIZE_TX_CONTROL);
	skb_trim(skb, trim_length);

	/* free the associated frame in out image of the lmac memory
	   map. Normally free only if bit IC_FREE is *not* set (meaning
	   that we did not set it).
	 */
	if (!(flags & ISLSM_IC_FLAG_FREE))
		islsm_free(&islsm->memory, lmac_addr);

	switch (type) {
	case ISLSM_TX_CONTROL_TYPE_FREQDONE:
		islsm_input_freqdone(netdev, skb);
		break;
	case ISLSM_TX_CONTROL_TYPE_TXDONE:
		islsm_input_txack(netdev, skb, lmac_addr);
		break;
	case ISLSM_TX_CONTROL_TYPE_STAT_READBACK:
		islsm_input_stats(netdev, skb);
		break;
	case ISLSM_TX_CONTROL_TYPE_EEPROM_READBACK:
		input_eeprom_frame(netdev, skb);
		break;
	default:
		printk(KERN_CRIT "unknown control packet "
		       "length %i, req_id %08x, type %04x\n",
		       le16_to_cpu(rx->id.length), rx->req_id, type);
		isl_dump_bytes(skb->data, skb->len);
		/* signal something went wrong */
		dev_kfree_skb(skb);
	}

	return;
}

/*
 * first level input function, dispatches on id
 */

void
islsm_data_input(struct net_device *netdev, struct sk_buff *skb)
{
	unsigned int magic1;

	/* please note : on the mgmt endpoint, packets with the
	 * mgmt_response flag not set should not generate responses on
	 * this pipe ! We have no way of making the distinction here
	 */

	/* add this for debug, temporarily */
//      islsm_data_debug(netdev, 0x81, skb->data, skb->len);
	if (skb->len == 0) {
		islog(L_DEBUG, "data_input : null packet\n");
		dev_kfree_skb(skb);
		return;
	}

	skb->dev = netdev;

	magic1 = le16_to_cpu(((struct islsm_id *) (skb->data))->magic1);

	islog(L_DEBUG, "islsm input packet magic %x\n", magic1);
	/* actually i should just check on an and with 0x8000, but until
	 * the fields are known, i'd rather not to... */
	switch (magic1 & ISLSM_ID_MASK) {
	case ISLSM_ID_DATA_PKT:
	case ISLSM_ID_MGMT_PKT:
		input_data_frame(netdev, skb);
		break;

	case ISLSM_ID_EEPROM_READBACK:
		islsm_input_islheader(netdev, skb);
		break;

	case ISLSM_ID_FAULT:
		islsm_input_fault(netdev, skb);
		break;

	default:
		islog(L_DEBUG, "unknown magic1 %i packet on data pipe\n",
		      magic1);
		islsm_data_debug(netdev, skb->data, skb->len);
		dev_kfree_skb(skb);
	};

	return;
}

EXPORT_SYMBOL(islsm_data_input);

static
    void
islsm_input_fault(struct net_device *netdev, struct sk_buff *skb)
{
	char *buffer = skb->data;
	while (!strncmp(buffer, "!MOR", 4)) {
		printk("%.4s", buffer);
		skb_pull(skb, 4);
		buffer = skb->data;
	}
#define DESCR_OFFSET 0x43c
	printk(KERN_CRIT "%.*s\n",
	       skb->len - DESCR_OFFSET, buffer + DESCR_OFFSET);
	islsm_data_debug(netdev, skb->data, skb->len);
	/* more to be written */
}

void
islsm_bootup_input(struct net_device *netdev, struct sk_buff *skb)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	char *buffer = (char *) skb->data;

	/* don't do anything fancy for now */
	islog(L_DATA, "bootup input :\n");
	islsm_data_debug(netdev, skb->data, skb->len);

	/* When receiving g, we're done !
	 * Maybe we should split the receive OK / send go / receive g process
	 * Someone tests this ?
	 */
	if (!strncmp(buffer, "ERROR", 5)) {
		printk(KERN_ERR "FW Upload not successful: (%.*s)\n",
		       skb->len, buffer);
	} else if (!strncmp(buffer, "OK", 2)) {
		islog(L_DEBUG, "FW Upload successful: (%.*s)\n",
		      skb->len, buffer);
	} else if (!strncmp(buffer, "g", 1)) {
		islog(L_DEBUG, "FW boot successful: (%.*s)\n",
		      skb->len, buffer);
		complete(&islsm->dev_init_comp);
	}
	dev_kfree_skb(skb);
	return;
}

EXPORT_SYMBOL(islsm_bootup_input);

/*
 * eeprom readback input functions
 */

/* This slow function is now called at the end of the mgmt readback */
/* maybe this should be done automagically... */
void
islsm_parse_eeprom(struct net_device *netdev)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct islsm_mgmt_rx_header *mgmt_h =
	    (struct islsm_mgmt_rx_header *) islsm->mgmt_frame;
	struct islsm_mgmt_option *mgmt;
#ifdef MADWIFI
	struct ieee80211com *ic = &islsm->sc_ic;
#endif
	unsigned int next_option_offset;
	unsigned int run_length = 0;
	// Maximal observed frame size
	unsigned int total_length = 0x400;

	next_option_offset = le16_to_cpu(mgmt_h->preamble_length);
	/* This first offset is expressed in bytes */
	islog(L_FW, "mgmt frame header is :\n");
	islsm_data_debug(netdev, mgmt_h, next_option_offset + 12);
	mgmt = (struct islsm_mgmt_option *)
	    &(((uint8_t *) &(mgmt_h->data))[next_option_offset]);

	while (run_length < total_length) {
		unsigned str_length;
		unsigned int option_magic = le16_to_cpu(mgmt->magic);
		next_option_offset = le16_to_cpu(mgmt->length);
		str_length = (next_option_offset - 1) * 2;
		run_length += next_option_offset + 1;

		switch (option_magic) {
		case MGMT_NAME_OPTION:
			islog(L_FW, "Device identifies itself as  : %.*s\n",
			      str_length, mgmt->data);
			break;
		case MGMT_SERIAL_OPTION:
			islog(L_FW, "Device reports following S/N : %.*s\n",
			      str_length, mgmt->data);
			break;
		case MGMT_HWRX_OPTION:
			{
				struct islsm_hwrx_option *option =
				    (struct islsm_hwrx_option *) mgmt->data;
				/* build one hardware rx/tx filter field */
				islsm->smpar.rxhw =
				    option->rx_filter_info - RX_FILTER_CONST;
				islog(L_FW,
				      "Hardware rx informations:\n"
				      "RX filter field %i\n",
				      islsm->smpar.rxhw);
				islsm_data_debug(netdev, &mgmt->magic,
						 next_option_offset *
						 sizeof (uint16_t));
				break;
			}
		case MGMT_HWTYPE_OPTION:
			{
				struct islsm_hw_option *option =
				    (struct islsm_hw_option *) mgmt->data;
#if ISL_DEBUG
				unsigned int hwtype =
				    le32_to_cpu(*(uint32_t *) mgmt->data);
				islog(L_FW,
				      "Device reports hardware type : %08x\n",
				      hwtype);
				islog(L_FW, "Device is an isl38%02x\n",
				      option->isl);
#endif /* ISL_DEBUG */
				if (option->unk1 != HW_UNK1
				    || le16_to_cpu(option->unk2) != HW_UNK2)
					islog(L_FW,
					      "Unusual hardware information.\n"
					      "Please contact the module author with the above information.\n");
				break;
			}
		case MGMT_MAC_OPTION:
			islog(L_FW, "Device reported its MAC\n");
#ifdef MADWIFI
			IEEE80211_ADDR_COPY(ic->ic_myaddr, mgmt->data);
			IEEE80211_ADDR_COPY(netdev->dev_addr, mgmt->data);
#else
			memcpy(netdev->dev_addr, mgmt->data, ETH_ALEN);
#endif				/* MADWIFI */
			break;
		case MGMT_END_OPTION:
			printk(KERN_ERR
			       "End of options after %i bytes processed "
			       "without a final option seen\n", run_length);
			run_length = total_length;
			break;
		case MGMT_FREQ_3_OPTION:
			islog(L_FW, "radio freq3 option\n");
			{
				struct islsm_mgmt_freq3_option *dat =
				    (struct islsm_mgmt_freq3_option *)
				    mgmt->data;
				unsigned int nfreqs_max =
				    sizeof (islsm->finfo3) /
				    sizeof (islsm->finfo3[0]);
				unsigned int j;
				unsigned int nfreqs = dat->nelem;
				islsm_data_debug(netdev, &mgmt->magic,
						 next_option_offset *
						 sizeof (uint16_t));
				islog(L_FW, "%i channels\n", nfreqs);
				for (j = 0; j < nfreqs; j++) {
					unsigned int channel =
					    islsm_ref_to_chan(le16_to_cpu
							      (dat->
							       data[j].freq));

					if (channel >= nfreqs_max
					    || channel <= 0) {
						printk(KERN_ERR
						       "channel %i out of range!\n",
						       channel);
						continue;
					}
					islsm->finfo3[channel] = dat->data[j];
				}
			}
			break;
		case MGMT_FREQ_4_OPTION:
			islog(L_FW, "radio freq4 option\n");
			{
				struct islsm_mgmt_freq4_option *dat =
				    (struct islsm_mgmt_freq4_option *)
				    mgmt->data;
				struct islsm_freq_option4 *entry =
				    (struct islsm_freq_option4 *) dat->data;

				unsigned int nfreqs = dat->nfreqs;
				unsigned int nfreqs_max =
				    sizeof (islsm->finfo4) /
				    sizeof (islsm->finfo4[0]);

				unsigned int j, i;
				unsigned int extended =
				    (dat->flags & FREQ4_TYPE_EXTENDED);
				unsigned int nsettings = (dat->nsettings);

				islog(L_FW,
				      "%i channels, %i settings per channels\n",
				      nfreqs, nsettings);

				islsm_data_debug(netdev, &mgmt->magic,
						 next_option_offset *
						 sizeof (uint16_t));
				BUG_ON(nsettings > ISLSM_CHANNEL_DEFS);
				islsm->option4_nelems = nsettings;
				for (j = 0; j < nfreqs; j++) {
					/* FIXME : depends on */
					unsigned int channel =
					    islsm_ref_to_chan(le16_to_cpu
							      (entry->freq));
					if (channel >= nfreqs_max
					    || 0 >= channel) {
						printk(KERN_ERR
						       "channel %i out of range!\n",
						       channel);
						break;
					}
					/* store the frame and do the calculations already */
					if (!extended) {
						struct islsm_freq_option4_s

						*sparse =
						    (struct
						     islsm_freq_option4_s
						     *) entry->data;
						for (i = 0; i < nsettings; i++) {
							struct
							    islsm_freq_option4_f

							*command =
							    &islsm->
							    finfo4[channel]
							    [i].command;
#define SUB(x,y) (uint8_t)((x) - (y)) > (x) ? 0 : (x) - (y)
							command->head =
							    sparse[i].head;
							command->tail =
							    sparse[i].tail;
							command->
							    subtails[3] =
							    SUB(command->
								tail, 12);
							command->
							    subtails[2] =
							    SUB(command->
								subtails
								[3], 12);
							command->
							    subtails[1] =
							    SUB(command->
								subtails
								[2], 12);
							command->
							    subtails[0] =
							    SUB(command->
								subtails
								[1], 14);
#undef SUB
							islsm->finfo4[channel]
							    [i].padding = 0;
						}
						entry =
						    (struct
						     islsm_freq_option4 *)
						    &sparse[nsettings];
					} else {	/* we have the complete
							   stack */
						char

						*data;
						struct islsm_freq_option4_f

						*full =
						    (struct
						     islsm_freq_option4_f
						     *) entry->data;
						for (i = 0; i < nsettings; i++) {
							islsm->finfo4[channel]
							    [i].command =
							    full[i];
							islsm->finfo4[channel]
							    [i].padding = 0;
						}
						// would be so easy with skb...
						data = (char *)
						    &full[nsettings];
						data++;
						/* this will work with my device, but is this
						 * solid ? -- skip one padding
						 * byte */
						entry =
						    (struct
						     islsm_freq_option4 *)
						    data;
					}
				}
			}
//              case MGMT_FREQ_5_OPTION :
//                      islsm_dbg("islsm freq5 option");
			// data ?
			break;
		case MGMT_FREQ_6_OPTION:
			islog(L_FW, "islsm freq6 option\n");
			{
				struct islsm_freq_struct3 *dat =
				    (struct islsm_freq_struct3 *) mgmt->data;
				unsigned int nfreqs_max =
				    sizeof (islsm->finfo6) /
				    sizeof (islsm->finfo6[0]);
				unsigned int j;
				unsigned int nfreqs =
				    ((next_option_offset -
				      1) << 1) / sizeof (islsm->finfo6[0]);
				islsm_data_debug(netdev, &mgmt->magic,
						 next_option_offset *
						 sizeof (uint16_t));
				islog(L_FW,
				      "islsm freq6 array has %i elements\n",
				      nfreqs);
				for (j = 0; j < nfreqs; j++) {
					unsigned int channel =
					    islsm_ref_to_chan(le16_to_cpu
							      (dat[j].freq));
					if (channel >= nfreqs_max
					    || channel <= 0) {
						printk(KERN_ERR
						       "channel %i out of range!\n",
						       channel);
						continue;
					}
					islsm->finfo6[channel] = dat[j];
				}
			}
			break;
		case MGMT_FINALCRC_OPTION:
			/* display CRC ? */
			/* check CRC ? */
			islog(L_FW, "End of options after %i bytes processed\n",
			      run_length);
			run_length = total_length;
			break;
		default:
			islog(L_FW,
			      "Unknown option "
			      "length %i, magic %02x\n",
			      next_option_offset, option_magic);
			islsm_data_debug(netdev, &mgmt->magic,
					 next_option_offset *
					 sizeof (uint16_t));
		}
		/* skip to next option : This option offset is
		   expressed in 16-bits words */
		mgmt =
		    (struct islsm_mgmt_option
		     *) (((uint16_t *) &mgmt->magic) + next_option_offset);
	}
}

/*
 * Frame timeout management
 */

/* the timeout value must take into account the buffer preparation time
 * and usb transmit time. And maybe the multi-rate retry mechanism.
 * Safe value should be around 512ms */
static void __attribute__ ((unused))
islsm_ack_timeout(unsigned long data)
{
#if ISL_DEBUG
	uint32_t frame_addr = data;
	islog(L_FUNC, "ack timeout happened for frame %x\n", frame_addr);
#endif /* ISL_DEBUG */
	/* this needs more reverse-engeneering and a change in semantics
	   WRT the  empty_queue function, which really is a status
	   inquiry */
	/* Ask for a status of the frame */
	//(void) islsm_empty_queue(txq->netdev,txq->usb_id);
	// do nothing, just reuse it

//      (void) islsm_txqueue_free(txq->netdev, txq->usb_id);

	/* let's hope the sending is successfull, otherwise the
	   frame won't be freed */
	return;
}

static inline int
islsm_frame_timer(uint32_t frame_addr)
{
/* 	struct timer_list *tx_timer = &txq->tx_timer; */
/* 	tx_timer->expires = jiffies + ISLSM_ACK_TIMEOUT; */
/* 	tx_timer->data = (unsigned long) frame_addr; */
/* 	tx_timer->function = islsm_ack_timeout; */
/* 	add_timer(tx_timer); */
	return 0;
}

/*
 * helper functions
 */

static unsigned int
islsm_ref_to_chan(unsigned int ref)
{
#ifdef MADWIFI
	return ieee80211_mhz2ieee(ref, IEEE80211_CHAN_2GHZ);
#else
	/* kludgy as hell */
	unsigned int out;
#define ISLSM_REF_CHAN0 0x0967
	if (ref <= ISLSM_REF_CHAN0) {
		printk(KERN_ERR
		       "%s: Problem requesting channel of ref %i : too small\n",
		       DRV_NAME, ref);
		return 0;
	}
	out = (ref - ISLSM_REF_CHAN0) / 5;
	if (out > 14) {
		if (ref == 2484)
			return 14;
		printk(KERN_ERR
		       "%s: Problem requesting channel of ref %i : "
		       "channel %i too big\n", DRV_NAME, ref, out);
		return 0;
	}
	return out;
#undef ISLSM_REF_CHAN0
#endif				/* MADWIFI */
}

static void
islsm_data_debug(struct net_device *netdev, void *_data, int len)
{
	unsigned char *data;
	unsigned long int time;

	if (isl_debug & L_DATA) {
		data = _data;
		time = jiffies;
		printk(KERN_CRIT "[IN +%-6ld]\n", time);
		isl_dump_bytes(data, len);
	}
}
