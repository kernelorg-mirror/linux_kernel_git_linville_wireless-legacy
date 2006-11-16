/*

  Broadcom BCM43xx wireless driver

  Transmission (TX/RX) related functions.

  Copyright (C) 2005 Martin Langer <martin-langer@gmx.de>
  Copyright (C) 2005 Stefano Brivio <st3@riseup.net>
  Copyright (C) 2005, 2006 Michael Buesch <mbuesch@freenet.de>
  Copyright (C) 2005 Danny van Dyk <kugelfang@gentoo.org>
  Copyright (C) 2005 Andreas Jaggi <andreas.jaggi@waterwave.ch>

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

#include "bcm43xx_xmit.h"
#include "bcm43xx_radio.h"
#include "bcm43xx_dma.h"
#include "bcm43xx_pio.h"


/* Extract the bitrate out of a CCK PLCP header. */
static u8 bcm43xx_plcp_get_bitrate_cck(struct bcm43xx_plcp_hdr6 *plcp)
{
	switch (plcp->raw[0]) {
	case 0x0A:
		return BCM43xx_CCK_RATE_1MB;
	case 0x14:
		return BCM43xx_CCK_RATE_2MB;
	case 0x37:
		return BCM43xx_CCK_RATE_5MB;
	case 0x6E:
		return BCM43xx_CCK_RATE_11MB;
	}
	assert(0);
	return 0;
}

/* Extract the bitrate out of an OFDM PLCP header. */
static u8 bcm43xx_plcp_get_bitrate_ofdm(struct bcm43xx_plcp_hdr6 *plcp)
{
	switch (plcp->raw[0] & 0xF) {
	case 0xB:
		return BCM43xx_OFDM_RATE_6MB;
	case 0xF:
		return BCM43xx_OFDM_RATE_9MB;
	case 0xA:
		return BCM43xx_OFDM_RATE_12MB;
	case 0xE:
		return BCM43xx_OFDM_RATE_18MB;
	case 0x9:
		return BCM43xx_OFDM_RATE_24MB;
	case 0xD:
		return BCM43xx_OFDM_RATE_36MB;
	case 0x8:
		return BCM43xx_OFDM_RATE_48MB;
	case 0xC:
		return BCM43xx_OFDM_RATE_54MB;
	}
	assert(0);
	return 0;
}

u8 bcm43xx_plcp_get_ratecode_cck(const u8 bitrate)
{
	switch (bitrate) {
	case BCM43xx_CCK_RATE_1MB:
		return 0x0A;
	case BCM43xx_CCK_RATE_2MB:
		return 0x14;
	case BCM43xx_CCK_RATE_5MB:
		return 0x37;
	case BCM43xx_CCK_RATE_11MB:
		return 0x6E;
	}
	assert(0);
	return 0;
}

u8 bcm43xx_plcp_get_ratecode_ofdm(const u8 bitrate)
{
	switch (bitrate) {
	case BCM43xx_OFDM_RATE_6MB:
		return 0xB;
	case BCM43xx_OFDM_RATE_9MB:
		return 0xF;
	case BCM43xx_OFDM_RATE_12MB:
		return 0xA;
	case BCM43xx_OFDM_RATE_18MB:
		return 0xE;
	case BCM43xx_OFDM_RATE_24MB:
		return 0x9;
	case BCM43xx_OFDM_RATE_36MB:
		return 0xD;
	case BCM43xx_OFDM_RATE_48MB:
		return 0x8;
	case BCM43xx_OFDM_RATE_54MB:
		return 0xC;
	}
	assert(0);
	return 0;
}

void bcm43xx_generate_plcp_hdr(struct bcm43xx_plcp_hdr4 *plcp,
			       const u16 octets, const u8 bitrate)
{
	__le32 *data = &(plcp->data);
	__u8 *raw = plcp->raw;

	if (bcm43xx_is_ofdm_rate(bitrate)) {
		*data = bcm43xx_plcp_get_ratecode_ofdm(bitrate);
		assert(!(octets & 0xF000));
		*data |= (octets << 5);
		*data = cpu_to_le32(*data);
	} else {
		u32 plen;

		plen = octets * 16 / bitrate;
		if ((octets * 16 % bitrate) > 0) {
			plen++;
			if ((bitrate == BCM43xx_CCK_RATE_11MB)
			    && ((octets * 8 % 11) < 4)) {
				raw[1] = 0x84;
			} else
				raw[1] = 0x04;
		} else
			raw[1] = 0x04;
		*data |= cpu_to_le32(plen << 16);
		raw[0] = bcm43xx_plcp_get_ratecode_cck(bitrate);
	}
}

static u8 bcm43xx_calc_fallback_rate(u8 bitrate)
{
	switch (bitrate) {
	case BCM43xx_CCK_RATE_1MB:
		return BCM43xx_CCK_RATE_1MB;
	case BCM43xx_CCK_RATE_2MB:
		return BCM43xx_CCK_RATE_1MB;
	case BCM43xx_CCK_RATE_5MB:
		return BCM43xx_CCK_RATE_2MB;
	case BCM43xx_CCK_RATE_11MB:
		return BCM43xx_CCK_RATE_5MB;
	case BCM43xx_OFDM_RATE_6MB:
		return BCM43xx_CCK_RATE_5MB;
	case BCM43xx_OFDM_RATE_9MB:
		return BCM43xx_OFDM_RATE_6MB;
	case BCM43xx_OFDM_RATE_12MB:
		return BCM43xx_OFDM_RATE_9MB;
	case BCM43xx_OFDM_RATE_18MB:
		return BCM43xx_OFDM_RATE_12MB;
	case BCM43xx_OFDM_RATE_24MB:
		return BCM43xx_OFDM_RATE_18MB;
	case BCM43xx_OFDM_RATE_36MB:
		return BCM43xx_OFDM_RATE_24MB;
	case BCM43xx_OFDM_RATE_48MB:
		return BCM43xx_OFDM_RATE_36MB;
	case BCM43xx_OFDM_RATE_54MB:
		return BCM43xx_OFDM_RATE_48MB;
	}
	assert(0);
	return 0;
}

static
__le16 bcm43xx_calc_duration(const struct ieee80211_hdr *wireless_header,
				u8 bitrate)
{
	const u16 frame_ctl = le16_to_cpu(wireless_header->frame_control);
	__le16 duration_id = wireless_header->duration_id;

	switch (frame_ctl & IEEE80211_FCTL_FTYPE) {
	case IEEE80211_FTYPE_DATA:
	case IEEE80211_FTYPE_MGMT:
		//TODO: Steal the code from ieee80211, once it is completed there.
		break;
	case IEEE80211_FTYPE_CTL:
		/* Use the original duration/id. */
		break;
	default:
		assert(0);
	}

	return duration_id;
}

static inline
u16 ceiling_div(u16 dividend, u16 divisor)
{
	return ((dividend + divisor - 1) / divisor);
}

static void bcm43xx_generate_rts(const struct bcm43xx_phyinfo *phy,
				 struct bcm43xx_txhdr_fw3 *txhdr,
				 u16 *flags,
				 u8 bitrate,
				 const struct ieee80211_hdr *wlhdr)
{
	u16 fctl;
	u16 dur;
	u8 fallback_bitrate;
	int ofdm_modulation;
	int fallback_ofdm_modulation;
	u8 *sa, *da;
	u16 flen;

	sa = ieee80211_get_SA((struct ieee80211_hdr *)wlhdr);
	da = ieee80211_get_DA((struct ieee80211_hdr *)wlhdr);
	fallback_bitrate = bcm43xx_calc_fallback_rate(bitrate);
	ofdm_modulation = !(bcm43xx_is_cck_rate(bitrate));
	fallback_ofdm_modulation = !(bcm43xx_is_cck_rate(fallback_bitrate));

	flen = sizeof(u16) + sizeof(u16) + ETH_ALEN + ETH_ALEN + FCS_LEN,
	bcm43xx_generate_plcp_hdr((struct bcm43xx_plcp_hdr4 *)(&txhdr->rts_cts_plcp),
				  flen, bitrate);
	bcm43xx_generate_plcp_hdr((struct bcm43xx_plcp_hdr4 *)(&txhdr->rts_cts_fallback_plcp),
				  flen, fallback_bitrate);
	fctl = IEEE80211_FTYPE_CTL | IEEE80211_STYPE_RTS;
	dur = le16_to_cpu(wlhdr->duration_id);
/*FIXME: should we test for dur==0 here and let it unmodified in this case?
 *       The following assert checks for this case...
 */
assert(dur);
/*FIXME: The duration calculation is not really correct.
 *       I am not 100% sure which bitrate to use. We use the RTS rate here,
 *       but this is likely to be wrong.
 */
	if (phy->type == BCM43xx_PHYTYPE_A) {
		/* Three times SIFS */
		dur += 16 * 3;
		/* Add ACK duration. */
		dur += ceiling_div((16 + 8 * (14 /*bytes*/) + 6) * 10,
				   bitrate * 4);
		/* Add CTS duration. */
		dur += ceiling_div((16 + 8 * (14 /*bytes*/) + 6) * 10,
				   bitrate * 4);
	} else {
		/* Three times SIFS */
		dur += 10 * 3;
		/* Add ACK duration. */
		dur += ceiling_div(8 * (14 /*bytes*/) * 10,
				   bitrate);
		/* Add CTS duration. */
		dur += ceiling_div(8 * (14 /*bytes*/) * 10,
				   bitrate);
	}

	txhdr->rts_cts_frame_control = cpu_to_le16(fctl);
	txhdr->rts_cts_dur = cpu_to_le16(dur);
//printk(MAC_FMT "  " MAC_FMT "  " MAC_FMT "\n", MAC_ARG(wlhdr->addr1), MAC_ARG(wlhdr->addr2), MAC_ARG(wlhdr->addr3));
//printk(MAC_FMT "  " MAC_FMT "\n", MAC_ARG(sa), MAC_ARG(da));
	memcpy(txhdr->rts_cts_mac1, wlhdr->addr1, ETH_ALEN);//FIXME!
	memcpy(txhdr->rts_cts_mac2, sa, ETH_ALEN);

	*flags |= BCM43xx_TXHDRFLAG_RTSCTS;
	*flags |= BCM43xx_TXHDRFLAG_RTS;
	if (ofdm_modulation)
		*flags |= BCM43xx_TXHDRFLAG_RTSCTS_OFDM;
	if (fallback_ofdm_modulation)
		*flags |= BCM43xx_TXHDRFLAG_RTSCTSFALLBACK_OFDM;
}

static void generate_txhdr_fw3(struct bcm43xx_private *bcm,
			       struct bcm43xx_txhdr_fw3 *txhdr,
			       const unsigned char *fragment_data,
			       unsigned int fragment_len,
			       const struct ieee80211_tx_control *txctl,
			       u16 cookie)
{
	const struct bcm43xx_phyinfo *phy = bcm43xx_current_phy(bcm);
	const struct ieee80211_hdr *wireless_header = (const struct ieee80211_hdr *)fragment_data;
	u16 fctl = le16_to_cpu(wireless_header->frame_control);
	u8 bitrate;
	u8 fallback_bitrate;
	int ofdm_modulation;
	int fallback_ofdm_modulation;
	u16 plcp_fragment_len = fragment_len;
	u16 flags = 0;
	u16 control = 0;
	u16 wsec_rate = 0;

	/* No support for HW encryption with v3 firmware. */
	assert((txctl->flags & IEEE80211_TXCTL_DO_NOT_ENCRYPT) || txctl->key_idx < 0);

	/* Now construct the TX header. */
	memset(txhdr, 0, sizeof(*txhdr));

	bitrate = txctl->tx_rate;
	ofdm_modulation = !(bcm43xx_is_cck_rate(bitrate));
	fallback_bitrate = bcm43xx_calc_fallback_rate(bitrate);
	fallback_ofdm_modulation = !(bcm43xx_is_cck_rate(fallback_bitrate));

	/* Set Frame Control from 80211 header. */
	txhdr->frame_control = wireless_header->frame_control;
	/* Copy address1 from 80211 header. */
	memcpy(txhdr->mac1, wireless_header->addr1, 6);
	/* Set the fallback duration ID. */
	txhdr->fallback_dur_id = bcm43xx_calc_duration(wireless_header,
						       fallback_bitrate);
	/* Set the cookie (used as driver internal ID for the frame) */
	txhdr->cookie = cpu_to_le16(cookie);

	/* Hardware appends FCS. */
	plcp_fragment_len += FCS_LEN;
	/* Generate the PLCP header and the fallback PLCP header. */
	bcm43xx_generate_plcp_hdr((struct bcm43xx_plcp_hdr4 *)(&txhdr->plcp),
				  plcp_fragment_len, bitrate);
	bcm43xx_generate_plcp_hdr(&txhdr->fallback_plcp, plcp_fragment_len,
				  fallback_bitrate);

	/* Set the CONTROL field */
	if (ofdm_modulation)
		control |= BCM43xx_TXHDRCTL_OFDM;
	if (bcm->short_preamble)
		control |= BCM43xx_TXHDRCTL_SHORT_PREAMBLE;
	control |= (phy->antenna_diversity << BCM43xx_TXHDRCTL_ANTENNADIV_SHIFT)
		   & BCM43xx_TXHDRCTL_ANTENNADIV_MASK;

	/* Set the FLAGS field */
	if (!(txctl->flags & IEEE80211_TXCTL_NO_ACK))
		flags |= BCM43xx_TXHDRFLAG_EXPECTACK;
	if (!(((fctl & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_CTL) &&
	      ((fctl & IEEE80211_FCTL_STYPE) == IEEE80211_STYPE_PSPOLL)))
		flags |= 0x10;
	if (fallback_ofdm_modulation)
		flags |= BCM43xx_TXHDRFLAG_FALLBACKOFDM;
	if (txctl->flags & IEEE80211_TXCTL_FIRST_FRAGMENT)
		flags |= BCM43xx_TXHDRFLAG_FIRSTFRAGMENT;

	/* Set WSEC/RATE field */
	wsec_rate |= (txhdr->plcp.raw[0] << BCM43xx_TXHDR_RATE_SHIFT)
		     & BCM43xx_TXHDR_RATE_MASK;

	/* Generate the RTS/CTS packet, if required. */
	/* FIXME: We should first try with CTS-to-self,
	 *        if we are on 80211g. If we get too many
	 *        failures (hidden nodes), we should switch back to RTS/CTS.
	 */
	if (txctl->flags & IEEE80211_TXCTL_USE_RTS_CTS) {
		bcm43xx_generate_rts(phy, txhdr, &flags,
				     txctl->rts_cts_rate,
				     wireless_header);
	}

	txhdr->flags = cpu_to_le16(flags);
	txhdr->control = cpu_to_le16(control);
	txhdr->wsec_rate = cpu_to_le16(wsec_rate);
}

static void generate_txhdr_fw4(struct bcm43xx_private *bcm,
			       struct bcm43xx_txhdr_fw4 *txhdr,
			       const unsigned char *fragment_data,
			       unsigned int fragment_len,
			       const struct ieee80211_tx_control *txctl,
			       u16 cookie)
{
	const struct bcm43xx_phyinfo *phy = bcm43xx_current_phy(bcm);
	const struct bcm43xx_radioinfo *radio = bcm43xx_current_radio(bcm);
	const struct ieee80211_hdr *wlhdr = (const struct ieee80211_hdr *)fragment_data;
	int use_encryption = ((!(txctl->flags & IEEE80211_TXCTL_DO_NOT_ENCRYPT)) &&
			      (txctl->key_idx >= 0));
	u16 fctl = le16_to_cpu(wlhdr->frame_control);
	u8 rate, rate_fb;
	int rate_ofdm, rate_fb_ofdm;
	unsigned int plcp_fragment_len;
	u32 mac_ctl = 0;
	u16 phy_ctl = 0;
	u8 extra_ft = 0;

	memset(txhdr, 0, sizeof(*txhdr));

	rate = txctl->tx_rate;
	rate_ofdm = bcm43xx_is_ofdm_rate(rate);
	rate_fb = bcm43xx_calc_fallback_rate(rate);
	rate_fb_ofdm = bcm43xx_is_ofdm_rate(rate_fb);

	if (rate_ofdm)
		txhdr->phy_rate = bcm43xx_plcp_get_ratecode_ofdm(rate);
	else
		txhdr->phy_rate = bcm43xx_plcp_get_ratecode_cck(rate);
	//TODO RTS phyrate
	txhdr->mac_frame_ctl = wlhdr->frame_control;
	memcpy(txhdr->tx_receiver, wlhdr->addr1, 6);
	txhdr->dur_fb = bcm43xx_calc_duration(wlhdr, rate_fb);

	plcp_fragment_len = fragment_len + FCS_LEN;
	if (use_encryption) {
		u8 key_idx = (u16)(txctl->key_idx);
		struct bcm43xx_key *key;
		int wlhdr_len;
		size_t iv_len;

		assert(key_idx < bcm->max_nr_keys);
		key = &(bcm->key[key_idx]);

		if (key->enabled) {
			/* Hardware appends ICV. */
			plcp_fragment_len += txctl->icv_len;

			/* We must adjust the key index here. We got the "physical"
			 * key index, but the ucode uses it slightly different.
			 */
			if (key_idx >= 4)
				key_idx -= 4;
			mac_ctl |= (key_idx << BCM43xx_TX4_MAC_KEYIDX_SHIFT) &
				   BCM43xx_TX4_MAC_KEYIDX;
			mac_ctl |= (key->algorithm << BCM43xx_TX4_MAC_KEYALG_SHIFT) &
				   BCM43xx_TX4_MAC_KEYALG;
			wlhdr_len = ieee80211_get_hdrlen(fctl);
			iv_len = min((size_t)txctl->iv_len,
				     ARRAY_SIZE(txhdr->iv));
			memcpy(txhdr->iv, ((u8 *)wlhdr) + wlhdr_len, iv_len);
		}
	}
	bcm43xx_generate_plcp_hdr((struct bcm43xx_plcp_hdr4 *)(&txhdr->plcp),
				  plcp_fragment_len, rate);
	bcm43xx_generate_plcp_hdr((struct bcm43xx_plcp_hdr4 *)(&txhdr->plcp_fb),
				  plcp_fragment_len, rate_fb);

	/* Extra Frame Types */
	if (rate_fb_ofdm)
		extra_ft |= BCM43xx_TX4_EFT_FBOFDM;

	/* Set channel radio code. Note that the micrcode ORs 0x100 to
	 * this value before comparing it to the value in SHM, if this
	 * is a 5Ghz packet.
	 */
	txhdr->chan_radio_code = radio->channel;

	/* PHY TX Control word */
	if (rate_ofdm)
		phy_ctl |= BCM43xx_TX4_PHY_OFDM;
	if (bcm->short_preamble)
		phy_ctl |= BCM43xx_TX4_PHY_SHORTPRMBL;
	switch (txctl->antenna_sel) {
	case 0:
		phy_ctl |= BCM43xx_TX4_PHY_ANTLAST;
		break;
	case 1:
		phy_ctl |= BCM43xx_TX4_PHY_ANT0;
		break;
	case 2:
		phy_ctl |= BCM43xx_TX4_PHY_ANT1;
		break;
	default:
		assert(0);
	}

	/* MAC control */
	if (!(txctl->flags & IEEE80211_TXCTL_NO_ACK))
		mac_ctl |= BCM43xx_TX4_MAC_ACK;
	if (!(((fctl & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_CTL) &&
	      ((fctl & IEEE80211_FCTL_STYPE) == IEEE80211_STYPE_PSPOLL)))
		mac_ctl |= BCM43xx_TX4_MAC_HWSEQ;
	if (txctl->flags & IEEE80211_TXCTL_FIRST_FRAGMENT)
		mac_ctl |= BCM43xx_TX4_MAC_STMSDU;
	if (phy->type == BCM43xx_PHYTYPE_A)
		mac_ctl |= BCM43xx_TX4_MAC_5GHZ;

	if (txctl->flags & IEEE80211_TXCTL_USE_RTS_CTS) {
		//TODO
	}

	/* Magic cookie */
	txhdr->cookie = cpu_to_le16(cookie);

	/* Apply the bitfields */
	txhdr->mac_ctl = cpu_to_le32(mac_ctl);
	txhdr->phy_ctl = cpu_to_le16(phy_ctl);
	txhdr->extra_ft = extra_ft;
}

void bcm43xx_generate_txhdr(struct bcm43xx_private *bcm,
			    u8 *txhdr,
			    const unsigned char *fragment_data,
			    unsigned int fragment_len,
			    const struct ieee80211_tx_control *txctl,
			    u16 cookie)
{
	struct bcm43xx_phyinfo *phy = bcm43xx_current_phy(bcm);

	switch (phy->fw) {
	case BCM43xx_FW_3:
		generate_txhdr_fw3(bcm, (struct bcm43xx_txhdr_fw3 *)txhdr,
				   fragment_data, fragment_len,
				   txctl, cookie);
		break;
	case BCM43xx_FW_4:
		generate_txhdr_fw4(bcm, (struct bcm43xx_txhdr_fw4 *)txhdr,
				   fragment_data, fragment_len,
				   txctl, cookie);
		break;
	default:
		assert(0);
	}
}

static s8 bcm43xx_rssi_postprocess(struct bcm43xx_private *bcm,
				   u8 in_rssi, int ofdm,
				   int adjust_2053, int adjust_2050)
{
	struct bcm43xx_radioinfo *radio = bcm43xx_current_radio(bcm);
	struct bcm43xx_phyinfo *phy = bcm43xx_current_phy(bcm);
	s32 tmp;

	switch (radio->version) {
	case 0x2050:
		if (ofdm) {
			tmp = in_rssi;
			if (tmp > 127)
				tmp -= 256;
			tmp *= 73;
			tmp /= 64;
			if (adjust_2050)
				tmp += 25;
			else
				tmp -= 3;
		} else {
			if (bcm->sprom.r1.boardflags_lo & BCM43xx_BFL_RSSI) {
				if (in_rssi > 63)
					in_rssi = 63;
				tmp = radio->nrssi_lt[in_rssi];
				tmp = 31 - tmp;
				tmp *= -131;
				tmp /= 128;
				tmp -= 57;
			} else {
				tmp = in_rssi;
				tmp = 31 - tmp;
				tmp *= -149;
				tmp /= 128;
				tmp -= 68;
			}
			if (phy->type == BCM43xx_PHYTYPE_G &&
			    adjust_2050)
				tmp += 25;
		}
		break;
	case 0x2060:
		if (in_rssi > 127)
			tmp = in_rssi - 256;
		else
			tmp = in_rssi;
		break;
	default:
		tmp = in_rssi;
		tmp -= 11;
		tmp *= 103;
		tmp /= 64;
		if (adjust_2053)
			tmp -= 109;
		else
			tmp -= 83;
	}

	return (s8)tmp;
}

//TODO
#if 0
static s8 bcm43xx_rssinoise_postprocess(struct bcm43xx_private *bcm,
					u8 in_rssi)
{
	struct bcm43xx_phyinfo *phy = bcm43xx_current_phy(bcm);
	s8 ret;

	if (phy->type == BCM43xx_PHYTYPE_A) {
		//TODO: Incomplete specs.
		ret = 0;
	} else
		ret = bcm43xx_rssi_postprocess(bcm, in_rssi, 0, 1, 1);

	return ret;
}
#endif

void bcm43xx_rx(struct bcm43xx_private *bcm,
		struct sk_buff *skb,
		const void *_rxhdr)
{
	struct ieee80211_rx_status status;
	struct bcm43xx_plcp_hdr6 *plcp;
	struct ieee80211_hdr *wlhdr;
	u16 fctl;
	u16 phystat0, phystat3, chanstat, mactime;
	u32 macstat;
	u16 chanid;
	u8 jssi;
	int padding;

	memset(&status, 0, sizeof(status));

	/* Get metadata about the frame from the header. */
	switch (bcm43xx_current_phy(bcm)->fw) {
	case BCM43xx_FW_3: {
		const struct bcm43xx_rxhdr_fw3 *rxhdr = _rxhdr;

		phystat0 = le16_to_cpu(rxhdr->phy_status0);
		phystat3 = le16_to_cpu(rxhdr->phy_status3);
		jssi = rxhdr->jssi;
		macstat = le16_to_cpu(rxhdr->mac_status);
		mactime = le16_to_cpu(rxhdr->mac_time);
		chanstat = le16_to_cpu(rxhdr->channel);
		break;
	}
	case BCM43xx_FW_4: {
		const struct bcm43xx_rxhdr_fw4 *rxhdr = _rxhdr;

		phystat0 = le16_to_cpu(rxhdr->phy_status0);
		phystat3 = le16_to_cpu(rxhdr->phy_status3);
		jssi = rxhdr->jssi;
		macstat = le32_to_cpu(rxhdr->mac_status);
		mactime = le16_to_cpu(rxhdr->mac_time);
		chanstat = le16_to_cpu(rxhdr->channel);
		break;
	}
	default:
		assert(0);
		return;
	}

	if (macstat & BCM43xx_RX_MAC_FCSERR)
		bcm->ieee_stats.dot11FCSErrorCount++;

	/* Skip PLCP and padding */
	padding = (macstat & BCM43xx_RX_MAC_PADDING) ? 2 : 0;
	plcp = (struct bcm43xx_plcp_hdr6 *)(skb->data + padding);
	skb_pull(skb, sizeof(struct bcm43xx_plcp_hdr6) + padding);
	/* The skb contains the Wireless Header + payload data now */
	wlhdr = (struct ieee80211_hdr *)(skb->data);
	fctl = le16_to_cpu(wlhdr->frame_control);

	skb_trim(skb, skb->len - FCS_LEN);

	if ((macstat & BCM43xx_RX_MAC_DEC) &&
	    !(macstat & BCM43xx_RX_MAC_DECERR)) {
		unsigned int keyidx;
		int wlhdr_len;
		int iv_len;
		int icv_len;

		keyidx = ((macstat & BCM43xx_RX_MAC_KEYIDX)
			  >> BCM43xx_RX_MAC_KEYIDX_SHIFT);
		/* We must adjust the key index here. We want the "physical"
		 * key index, but the ucode passed it slightly different.
		 */
		keyidx += 4;
		assert((keyidx >= 4) && (keyidx < bcm->max_nr_keys));

		if (bcm->key[keyidx].algorithm != BCM43xx_SEC_ALGO_NONE) {
			/* Remove PROTECTED flag to mark it as decrypted. */
			assert(fctl & IEEE80211_FCTL_PROTECTED);
			fctl &= ~IEEE80211_FCTL_PROTECTED;
			wlhdr->frame_control = cpu_to_le16(fctl);

			wlhdr_len = ieee80211_get_hdrlen(fctl);
			if (skb->data[wlhdr_len + 3] & (1 << 5)) {
				/* The Ext-IV Bit is set in the "KeyID"
				 * octet of the IV.
				 */
				iv_len = 8;
				icv_len = 8;
			} else {
				iv_len = 4;
				icv_len = 4;
			}

			/* Remove the IV */
			memmove(skb->data + iv_len, skb->data, wlhdr_len);
			skb_pull(skb, iv_len);
			/* Remove the ICV */
			skb_trim(skb, skb->len - icv_len);

			status.flag |= RX_FLAG_DECRYPTED;
		}
	}

	status.signal = bcm43xx_rssi_postprocess(bcm, jssi,
					      (phystat0 & BCM43xx_RX_PHYST0_OFDM),
					      (phystat0 & BCM43xx_RX_PHYST0_GAINCTL),
					      (phystat3 & BCM43xx_RX_PHYST3_TRSTATE));
	status.noise = bcm->stats.link_noise;
	status.ssi = jssi;
	if (phystat0 & BCM43xx_RX_PHYST0_OFDM)
		status.rate = bcm43xx_plcp_get_bitrate_ofdm(plcp);
	else
		status.rate = bcm43xx_plcp_get_bitrate_cck(plcp);
	status.antenna = !!(phystat0 & BCM43xx_RX_PHYST0_ANT);
	status.mactime = mactime;

	chanid = (chanstat & BCM43xx_RX_CHAN_ID) >> BCM43xx_RX_CHAN_ID_SHIFT;
	switch (chanstat & BCM43xx_RX_CHAN_PHYTYPE) {
	case BCM43xx_PHYTYPE_A:
		status.phymode = MODE_IEEE80211A;
		status.freq = chanid;
		status.channel = bcm43xx_freq_to_channel_a(chanid);
		break;
	case BCM43xx_PHYTYPE_B:
		status.phymode = MODE_IEEE80211B;
		status.freq = chanid + 2400;
		status.channel = bcm43xx_freq_to_channel_bg(chanid + 2400);
		break;
	case BCM43xx_PHYTYPE_G:
		status.phymode = MODE_IEEE80211G;
		status.freq = chanid + 2400;
		status.channel = bcm43xx_freq_to_channel_bg(chanid + 2400);
		break;
	default:
		assert(0);
	}

	bcm->stats.last_rx = jiffies;
	ieee80211_rx_irqsafe(bcm->net_dev, skb, &status);
}

void bcm43xx_handle_txstatus(struct bcm43xx_private *bcm,
			     const struct bcm43xx_txstatus *status)
{
	bcm43xx_debugfs_log_txstat(bcm, status);

	if (status->intermediate)
		return;
	if (!status->acked)
		bcm->ieee_stats.dot11ACKFailureCount++;
	if (status->rts_count) {
		if (status->rts_count == 0xF) //FIXME
			bcm->ieee_stats.dot11RTSFailureCount++;
		else
			bcm->ieee_stats.dot11RTSSuccessCount++;
	}

	if (bcm43xx_using_pio(bcm))
		bcm43xx_pio_handle_txstatus(bcm, status);
	else
		bcm43xx_dma_handle_txstatus(bcm, status);
}

/* Handle TX status report as received through DMA/PIO queues */
void bcm43xx_handle_hwtxstatus(struct bcm43xx_private *bcm,
			       const struct bcm43xx_hwtxstatus *hw)
{
	struct bcm43xx_txstatus status;
	u8 tmp;

	status.cookie = le16_to_cpu(hw->cookie);
	status.seq = le16_to_cpu(hw->seq);
	status.phy_stat = hw->phy_stat;
	tmp = hw->count;
	status.frame_count = (tmp >> 4);
	status.rts_count = (tmp & 0x0F);
	tmp = hw->flags;
	status.supp_reason = ((tmp & 0x1C) >> 2);
	status.pm_indicated = !!(tmp & 0x80);
	status.intermediate = !!(tmp & 0x40);
	status.for_ampdu = !!(tmp & 0x20);
	status.acked = !!(tmp & 0x02);

	bcm43xx_handle_txstatus(bcm, &status);
}
