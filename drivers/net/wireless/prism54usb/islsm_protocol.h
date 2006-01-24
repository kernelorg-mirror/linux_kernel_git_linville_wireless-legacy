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

#ifndef _HAVE_PROTOCOL_H
#define _HAVE_PROTOCOL_H

#ifdef __linux__
#include <linux/types.h>
#include <linux/if_ether.h>
#endif				/* __linux__ */

/* firmware definitions */
#define FW_VERSION_STRING_LEN 20

/**** protocol parameters ****/
enum islsm_versions {
	ISLSM_DEVICE_USB_VER1 = 0,
	ISLSM_DEVICE_USB_VER2,
	ISLSM_DEVICE_PCI_VER1,
};

#define ISLSM_TX_TIMEOUT		(HZ/10)
#define ISLSM_ACK_TIMEOUT               (HZ*512/1000)

#define ISLSM_ACK_TIMER         0x1

/* softmac management for isl 802.11g devices. For now this softmac
 * relies on the madwifi stack. Plan is to port is to the hostap API.
 * If you would like to do this, please contact me */

// assuming those values are common
// if not, dispatch and add a field in islsm
// This equals 512 * 8 bits
#define ISLSM_MAX_FRAME_SIZE	4096
// we need 3 bytes more for alignment purposes
#define ISLSM_ALIGN_SPACE       3
#define ISLSM_INIT_BLOCK	0x03fc
#define ISLSM_MGMT_MEM_SIZE     0x2000

#define ISLSM_RXSPACE           0x3500

/*
   The sm_tx_p structure contains the values used to fill the header of
   a 802.11 packet sent to the device.  We maintain for now four sets of
   such parameters for data, mgmt, beacon and probe packets.
*/

struct sm_tx_p {
	/* flag : are we expecting an ack ? */
	int                     ack_timer;
	/* type of packet */
	uint32_t                id_magic1;
	/* value filled in the first byte of a tx data packet */
	/* maybe this one is only the rts/cts rate */
	uint16_t                req_type;
	/* those two fields make the flags parameters. I think are the
	 * number of retries authorized before sending a report about a
	 * packet not being transmitted */
//      uint8_t                      retry1;
//      uint8_t                      retry2;
	uint16_t                flags;
	uint8_t                 rateset[8];
	/* value filled in the rateset parameter */
	uint32_t                magic4;
	uint32_t                magic5;
	/* value filled in the type parameter */
	uint8_t                 frame_type;
};

/*
   The sm_filter_p structure contains the values used to fill the rx_tx
   filter sent to the device.  We maintain for now three sets of such
   parameters for different states of the 802.11 stack: assoc, scan,
   master.
*/

struct sm_filter_p {
	/* these are expected to be timeouts, but no idea really */
	uint16_t                rxtx_timeout1;
	uint16_t                rxtx_timeout2;
	uint8_t                 rxtx_rateset;
};

/*
   The sm_p structure summarizes all unknown or half-guessed values used
   in the driver for all kinds of packets.
 */

struct sm_p {
	/*** rx/tx filter parameters ***/
	/* some rx/tx filter value common to all packets */
	uint16_t                rxhw;
	struct sm_filter_p      assoc;
	struct sm_filter_p      scan;
	struct sm_filter_p      master;

	/*** data tx packets parameters ***/
	struct sm_tx_p          data;
	struct sm_tx_p          mgmt;
	struct sm_tx_p          beacon;
	struct sm_tx_p          probe;
};

/* These should be read from the mgmt frame
   I don't really know where they are located...
*/
#define ISLSM_NR_CHANNELS 14
#define ISLSM_NR_RATES 12	/* from what i can read in the packets */

/* rate information */
/* this rate table is actually present in the firmware header.
   Learn how to exctract it precisely */
#define ISLSM_TX_CTSONLY  0x20	/* set this flag and the device will CTS */
#define ISLSM_TX_RTSCTS   0x10	/* set this flag and the device will RTS */

#define ISLSM_TX_UNK1 0x10	/* i don't know what this means actually */

/* this seems to be present
   in all kinds of frames
   received on data and mgmt pipes */
struct islsm_rx {
	uint16_t                length;
	uint8_t                 padding[14];
	char                    data[];
} __attribute__ ((packed));

#define SIZE_RX sizeof(struct islsm_rx)

/* the tx'd packets start with a destination on 32 bits, we'll call that
   their "queue" hereafter */
struct islsm_tx {
	uint32_t                arm_addr;
/* until i sort out what this means... */
/* #define ISLSM_TX_QUEUE_CONFIG     0x00020200 */
/* #define ISLSM_TX_QUEUE_ZERO       0x0002006c */
/* #define ISLSM_TX_QUEUE_ZERO_VER2  0x00020070 */

//#define ISLSM_TX_CONTROL_FILTER_MAGIC6_VER1 0x02480c
//#define ISLSM_TX_CONTROL_FILTER_MAGIC6_VER2 0x024214
//#define ISLSM_TX_CONTROL_FILTER_MAGIC6_PCI  0x024790

/*
The variable part is at the same location in v2 devices
0x00020670
0x00020770
*/
	uint16_t                length;
#define ISLSM_MGMT_FOLLOWUP    0x2
	uint16_t                follower;
	uint8_t                 padding[8];
} __attribute__ ((packed));

#define SIZE_NET2280_H sizeof(struct islsm_tx)

/*
 * structure accounting for the different queues a prio queue would
 * probably be better. Must be able to link between queue and packet, so
 * that a tx timeout can reclaim a tx'd packet asynchronously (does the
 * 802.11 stack allow this ?)
 */
#define ISLSM_TX_QUEUE_MASK       0xF
#define ISLSM_TX_QUEUE_TX(x) (((x & ISLSM_TX_QUEUE_MASK) << 8) | islsm->smpar.datatx_reg)
#define ISLSM_TX_QUEUE_ID(x) (((x) >> 8) & ISLSM_TX_QUEUE_MASK)
/* this is observed maximum, i really don't know */
#define ISLSM_NR_TX_QUEUES 4

/* pimfor from the main driver. */
/* Guess what : same size, 12 bytes */
/*
typedef struct {
	uint8_t  version;
	uint8_t  operation;
	uint32_t oid;
	uint8_t  device_id;
	uint8_t  flags;
	uint32_t length;
} __attribute__ ((packed))
pimfor_header_t;
*/

/* the length should be the length of data *after* the header we're in */
struct islsm_id {
/* actually 2*uint8_t, channel + flags */
	uint16_t                magic1;
/* TX magic numbers */
#define ISLSM_TX_MGMT_ID   0x4000
#define ISLSM_TX_BEACON_ID 0x4002
/* sometimes data packets begin like this */
#define ISLSM_TX_DATA_ID   0x4010

/* Actually i think all bits in the first byte are meaningless and are
 * copied indiscriminately in the response packet. But looking at data
 * transactions, i'm not so confident... */
#define ISLSM_IC_FLAG_FREE              0x01
#define ISLSM_IC_TYPE_CTRL              0x80

#define ISLSM_TX_CONTROL_NORESPONSE_ID  0x8001
#define ISLSM_ID_EEPROM_READBACK        0x8000
#define ISLSM_ID_FAULT                  0x4d00

#define ISLSM_MGMT_FRAME              (1<<15)
#define ISLSM_DATA_FRAME              (1<<14)
/*
 * Set this bit if you don't want any response on the mgmt pipe. Usually
 * this is OK for settings only echoing their result (rx/tx filter
 * packets, frequency change packets
 */
/* get = 0 / set = 1
   must try get with zeroed buffer (i didn't try this !) !!!  */
#define ISLSM_ID_NO_MGMT_RESPONSE     (1 << 0)
/* this flag is an unknown quantity for me.
   seems usefull only for sending data  */
#define ISLSM_ID_UNKNOWN              (1 << 4)

/* The following magic numbers are coming along with data packets.
   We need to understand better what they mean so we get rid of this
   list */

// maybe means trap response too ?
#define ISLSM_ID_FCS_OK   (1 << 0)
#define ISLSM_ID_MASK     (0xff00)
#define ISLSM_ID_MGMT_PKT               0x0100
#define ISLSM_ID_DATA_PKT               0x0000

/* provide an example capture */
/* seen in non-monitor mode : 0x4c,0x54,0x5c,0x52 */
/* seen in real monitor mode : 0xb0,0xa0,0x84,0x80,0x70,
   0x74,0x60,0x64,0x4c,0x48,0x44,0x40,0x04,0x00 */
#define ISLSM_DATA_PKT_ACK  (1<<7)
	uint16_t                length;
} __attribute__ ((packed));

/* this is from the main driver. Guess what. 20 bytes. */
struct rfmon_header {
	uint16_t                unk0;	/* = 0x0000 */
	uint16_t                length;	/* = 0x1400 */
	uint32_t                clock;	/* 1MHz clock */
	uint8_t                 flags;
	uint8_t                 unk1;
	uint8_t                 rate;
	uint8_t                 unk2;
	uint16_t                freq;
	uint16_t                unk3;
	uint8_t                 rssi;
	uint8_t                 padding[3];
} __attribute__ ((packed));

/* packets wrapping a received 802.11 packet */
struct islsm_rx_packet_header {
	/* This first field to be put above */
	struct islsm_id         id;
	uint16_t                freq;	/* frequency, in MHz, le */
	uint8_t                 unknown1;
	uint8_t                 rate;	/* rate, same as specified for rateset on tx  */
	uint8_t                 signal_strength;	/* , in ?, le. Not sure about the meaning of the first byte, really */
	uint8_t                 padding2;
	uint16_t                unknown2;	/* this should not be hard -- noise ? Seems to
						 * be timestamp in master mode */
	uint32_t                timestamp;	/* timestamp, in microsec, le */
	uint32_t                padding;	/* no, this has a meaning. Set for some control
						 * frames */
} __attribute__ ((packed));

#define SIZE_RX_HEADER sizeof(struct islsm_rx_packet_header)

/* the above islsm_tx and islsm_rx headers often wrap this kind of packets */
struct islsm_tx_control {
	struct islsm_id         id;
	/* req_d precision : The device doesn't like them to be
	 * mangled. Be sure that they are _unique in the device_ ! it's
	 * used internally too, so sending two packets with the same
	 * req_id will confuse the device. Beware ! */
	/* small addition : in the driver, as a control packet is
	 * reserved, most control frames, using the bottom
	 * lmac address have this set to 0 */
	uint32_t                req_id;
	/* actually this is 2 16-bit fields */
	uint16_t                type;
#define ISLSM_TX_CONTROL_TYPE_FILTER_SET        0x0
#define ISLSM_TX_CONTROL_TYPE_CHANNEL_CHANGE    0x1
#define ISLSM_TX_CONTROL_TYPE_FREQDONE          0x2
#define ISLSM_TX_CONTROL_TYPE_FREEQUEUE         0x7
#define ISLSM_TX_CONTROL_TYPE_TXDONE            0x8
#define ISLSM_TX_CONTROL_TYPE_PING              0x9
#define ISLSM_TX_CONTROL_TYPE_STAT_READBACK     0xa
#define ISLSM_TX_CONTROL_TYPE_EEPROM_READBACK   0xc
#define ISLSM_TX_CONTROL_TYPE_LED               0xd

// Data TX flags
#define ISLSM_TX_CONTROL_TYPE_DATANOACK	       0x0
#define ISLSM_TX_CONTROL_TYPE_DATAACK	       0x1
// This seems to be a flags. When present ?
#define ISLSM_TX_CONTROL_TYPE_TXVER2           0x8000
	uint16_t                flags;
#define ISLSM_TX_CONTROL_FLAGS_ACK              0x0707
#define ISLSM_TX_CONTROL_FLAGS_NOACK	       0x0101

	char                    data[];
} __attribute__ ((packed));

#define SIZE_TX_CONTROL sizeof(struct islsm_tx_control)

/* subtypes neede for mgmt readback frame */

struct islsm_freq_struct3 {
	uint16_t                freq;
	uint16_t                data[4];
} __attribute__ ((packed));
typedef struct islsm_freq_struct3 islsm_freq_struct3_t;

struct islsm_mgmt_rx_header {
	uint32_t                magic1;
	uint16_t                padding1;
	uint16_t                preamble_length;	/* this is null for linksys devices, but is not null for SMC dongles, for instance */
	uint32_t                padding2;
	char                    data[];
} __attribute__ ((packed));

#define MGMT_MAX_FRAME_SIZE 0x100
struct islsm_mgmt_option {
	/* length of magic + data, in 16 bit words */
	uint16_t                length;
	uint16_t                magic;
#define MGMT_NAME_OPTION     0x0001
#define MGMT_SERIAL_OPTION   0x0003

#define MGMT_MAC_OPTION      0x0101

#define MGMT_HWRX_OPTION     0x1001
#define MGMT_HWTYPE_OPTION   0x1002

#define MGMT_FREQ_3_OPTION   0x1903	// array, with array length
#define MGMT_FREQ_4_OPTION   0x1904	// array, with array length, padded
#define MGMT_FREQ_5_OPTION   0x1905
#define MGMT_FREQ_6_OPTION   0x1906	// may be an array, without array length
#define MGMT_FINALCRC_OPTION 0x0000
#define MGMT_END_OPTION      0xffff
	char                    data[];
} __attribute__ ((packed));

struct islsm_hwrx_option {
	uint32_t                pad1;
#define RX_FILTER_CONST      0x88
	uint8_t                 rx_filter_info;
	uint8_t                 pad2[15];
};

struct islsm_hw_option {
	uint8_t                 unk1;
#define HW_UNK1 0x03
	uint8_t                 isl;
#define HW_3887 0x87
#define HW_3880 0x86
#define HW_3886 0x80
	uint16_t                unk2;
#define HW_UNK2 0x5501
} __attribute__ ((packed));

struct islsm_fw_option {
	/* length of data, in 32 bit words, le */
	uint32_t                magic;
	uint32_t                length;
#define LMAC_OPT_1 0x1
#define LMAC_OPT_2 0x2
#define LMAC_OPT_3 0x4
#define LMAC_OPT_4 0x101
#define LMAC_OPT_FINAL 0xff
#define LMAC_OPT_FLAG (1<<31)
	char                    data[];
} __attribute__ ((packed));

/**** MGMT_FREQ3 ****/

struct islsm_freq_struct1 {
	uint16_t                freq;	/* in MHz */
	uint8_t                 data[6];
} __attribute__ ((packed));
typedef struct islsm_freq_struct1 islsm_freq_struct1_t;

struct islsm_mgmt_freq3_option {
	/* number of elements */
	uint8_t                 flags;
	uint8_t                 nelem;
	struct islsm_freq_struct1 data[];
} __attribute__ ((packed));

/**** MGMT_FREQ4 ****/

/* uncomplete information */
struct islsm_freq_option4_s {
	uint16_t                head;
	uint8_t                 tail;
} __attribute__ ((packed));

struct islsm_freq_option4_f {
	uint16_t                head;
	uint8_t                 subtails[4];
	uint8_t                 tail;
} __attribute__ ((packed));

/* complete information, in command packet */
#define ISLSM_CHANNEL_DEFS 8
struct islsm_freq_substruct2 {
	struct islsm_freq_option4_f command;
	uint8_t                 padding;	/* separator; zero */
} __attribute__ ((packed));

typedef struct islsm_freq_substruct2 islsm_freq_substruct2_t;

struct islsm_freq_option4 {
	uint16_t                freq;
	char                    data[];
} __attribute__ ((packed));

struct islsm_mgmt_freq4_option {
	/* seen as 1 on Nicolas's device. maybe size of padding, in
	 * option of array ? -- of extended or not ? */
#define FREQ4_TYPE_SHORT    0x0
	/* seen on Nicolas' device */
#define FREQ4_TYPE_EXTENDED 0x1
	uint8_t                 flags;
	uint8_t                 nfreqs;
	/* this nsettings is 7 for nicolas' device, 8 for others. Is
	 * this the number of antenna, for instance ? */
	uint8_t                 nsettings;
	uint8_t                 type;
// Type here depends on above type and flags
	char                    data[];
} __attribute__ ((packed));

/*
 * Frequency setting packet
 */
struct islsm_tx_control_channel {
	uint16_t                magic1;
	uint16_t                magic2;
/* Setting when passive-scanning */
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC1_SCAN          0x2
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC2_SCAN          0x78
// OR with default scan values when reaching channel 14
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC1_SCAN_WRAP     0x8

/* Setting when active-scanning.
 * Such a frequency change packet triggers
 * the emission of the packet in slot ISLSM_FRAME_PROBE
 */
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC1_EMIT_TXSLOT    0x6
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC2_EMIT_TXSLOT    0x28

/* TX mode. When in this mode, subsequent TX packets with mode
 * ISLSM_FRAME_DATA, ISLSM_FRAME_MGMT, ISLSM_FRAME_BEACON are directly
 * emitted. A correct tx/rx filter is needed for BEACON type.
 */
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC1_TX            0x1
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC2_TX              0

/* This mode is used in ad-hoc mode, when you want to emit a packet
 * (null data in dabe's log) while still scanning. Is this possible ?
 * See for instance Dabe's log.
 */
#define ISLSM_TX_CONTROL_CHANNEL_MAGIC1_SET2          0x3
	uint8_t                 padding1[20];
	/* This is the channel definition, coming directly from the
	 * MGMT_FREQ6_OPTION */
	struct islsm_freq_struct3 freq;

	/* I guess this is the number of predefined settings for the
	 * radio. I only have one problem, i don't know what each of
	 * these configuration means, nor how to select which one...  */
	/* number of available settings and initial values are found
	 * during the mgmt readback in the MGMT_FREQ4_OPTION */
	uint8_t                 nsettings;

	/* Following 5 8-bits fields are unknown. They seem to come from
	 * the MGMT_FREQ_3_OPTION */
	uint8_t                 unknown1;	/* field unknown, the only one -- well no, goes
						 * with the following ones, i'd say */
	uint8_t                 l1data[4];	/* filled with values from l1 */

	/* The settings proper, zero-separated */
	struct islsm_freq_substruct2 str[ISLSM_CHANNEL_DEFS];
	uint32_t                padding;	/* filled with 0 in old firmware, repeat of l1data
						 * in newer devices */
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_CHANNEL sizeof(struct islsm_tx_control_channel)
#define FULL_TX_CONTROL_CHANNEL SIZE_TX_CONTROL + SIZE_TX_CONTROL_CHANNEL

struct islsm_tx_control_channel_ver2 {
	struct islsm_tx_control_channel basic_packet;
	uint32_t                padding;
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_CHANNEL_VER2 sizeof(struct islsm_tx_control_channel_ver2)
#define FULL_TX_CONTROL_CHANNEL_VER2 SIZE_TX_CONTROL + SIZE_TX_CONTROL_CHANNEL_VER2

/*
 * packet which sets the rx/tx filter
 */
struct islsm_tx_control_filter {
	/* This is a bitfield rather than a unique filter type. We
	   should understand in the firmware what is the effect of each
	   one of these */
	uint16_t                filter_type;
#define ISLSM_TX_CONTROL_FILTER_NOTYPE    0
#define ISLSM_TX_CONTROL_FILTER_STA       (1<<0)
#define ISLSM_TX_CONTROL_FILTER_ADHOC     (1<<1)
#define ISLSM_TX_CONTROL_FILTER_HOSTAP    (1<<2)
#define ISLSM_TX_CONTROL_FILTER_MONITOR   (1<<4)
// Seen in many snoops : 1<<5. means reset ?
#define ISLSM_TX_CONTROL_FILTER_RESET     (1<<5)
	uint8_t                 destination[ETH_ALEN];
	uint8_t                 source[ETH_ALEN];
// 2x uint8_t
	uint16_t                magic2;
// FIXME / TODO : understand what those fucking fields mean. If not
// zeroed, version2 devices are goind completely askew.
// Do cache-coloring in order to understand if their value is
// meaningfull in version1 devices.
// needs active testing in monitor more, i *think* that we have
// a filter bitfield here. But not sure.
#define ISLSM_TX_CONTROL_FILTER_MAGIC2_FORM1 0	//xde02
#define ISLSM_TX_CONTROL_FILTER_MAGIC2_FORM2 0	//xbd02
#define ISLSM_TX_CONTROL_FILTER_MAGIC2_FORM3 0	//xbd00
#define ISLSM_TX_CONTROL_FILTER_MAGIC2_STA     0	//xbd02
#define ISLSM_TX_CONTROL_FILTER_MAGIC2_MONITOR 0x0000
	uint32_t                magic3;
#define ISLSM_TX_CONTROL_FILTER_MAGIC3_FORM1   0
#define ISLSM_TX_CONTROL_FILTER_MAGIC3_STA     0x15f
#define ISLSM_TX_CONTROL_FILTER_MAGIC3_MONITOR 0x0
	/* array of rates. Only problem, I don't know what rate they
	   control. Certainly rx rates ? */
	uint8_t                 rates[8];
	/* leave about 0x3500 bytes from the top of the
	   device's frame space */
	uint32_t                rx_addr;

	/* Those two fields are still to be understood. There are
	   certain hints in the firmware though. Somebody should take
	   on this */
	uint16_t                magic7;
#define ISLSM_TX_CONTROL_FILTER_MAGIC7_VER1 0x0610
#define ISLSM_TX_CONTROL_FILTER_MAGIC7_VER2 0x0620
#define ISLSM_TX_CONTROL_FILTER_MAGIC7_PCI  0x0620
	uint16_t                rxhw;
	/* again see in firmware */
	uint16_t                magic8;
#define ISLSM_TX_CONTROL_FILTER_MAGIC8_STA   0x1f4
	uint16_t                magic9;
/* this is a time i think. Find out what it controls */
#define ISLSM_TX_CONTROL_FILTER_MAGIC9_FORM1 0xf642
#define ISLSM_TX_CONTROL_FILTER_MAGIC9_PCI   0xf642
	/* pfui ! */
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_FILTER sizeof(struct islsm_tx_control_filter)
#define FULL_TX_CONTROL_FILTER SIZE_TX_CONTROL + SIZE_TX_CONTROL_FILTER

/*
 * packet which controls the leds
 */
struct islsm_tx_control_led {
/* The workings of the mode is not really clear. Basically,
   a value of 1 will set the green led to blink on packet rx,
   all other values will go out of this mode */
	uint16_t                mode;
#define LED_MODE_SET       2
#define LED_MODE_RXBLINK   1

/* the leds will be under control of led_setting_temporary
   for temporary_setting_duration time, in msec, then they
   are set according to led_setting_permanent.
   This is for both leds.
   For instance, if you want the green led to blink while the
   red led is still on, be sure to set it to LED_GREEN | LED_RED
   otherwise the red led will be off during the blink */
	uint16_t                led_setting_temporary;
	uint16_t                led_setting_permanent;
#define LED_RED   1
#define LED_GREEN 2

	/* duration of the temporary settings, in ms */
	uint16_t                temporary_setting_duration;
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_LED sizeof(struct islsm_tx_control_led)
#define FULL_TX_CONTROL_LED SIZE_TX_CONTROL + SIZE_TX_CONTROL_LED

/*
 * packet which is sent to free a
 * queue where a frame has been alloc'd
 */

struct islsm_tx_control_freequeue {
	uint32_t                queue;
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_FREEQUEUE sizeof(struct islsm_tx_control_freequeue)
#define FULL_TX_CONTROL_FREEQUEUE SIZE_TX_CONTROL + SIZE_TX_CONTROL_FREEQUEUE

/*
 * Data sending packet
 */

struct islsm_wepkey {
	uint8_t                 key_present;
#define ISLSM_WEPKEY_PRESENT 0x1
	uint8_t                 key_length;
	uint8_t                 key[16];
} __attribute__ ((packed));

struct islsm_tx_control_allocdata {
/* I'd bet this is the rate */
#define ISLSM_TX_FRAME_MAGIC1_UNSPEC	0x0
/* range [0-8] + bitmask 20 / 10 */
	uint8_t                 rateset[8];
/* maybe offload type */
	uint16_t                padding;
	struct islsm_wepkey     wepkey;
	uint32_t                frame_type;
/* frame type that will be emitted at once. Allows concurrent
   sendings */
#define ISLSM_FRAME_DATA		 0x4
/* frame type that will be emitted at once. difference with above ? */
#define ISLSM_FRAME_MGMT            	 0x2
/* frame type that will be emitted once upon a certain frequency change
   (see code). Queue will be freed by a free queue request or by an
   allocation of a frame of the same type */
#define ISLSM_FRAME_PROBE                0x1
/* frame type that will be emitted at regular intervals upon loading of
   the right rx/tx filter. Queue will be freed by a free queue or by an
   allocation of a frame of the same type. */
#define ISLSM_FRAME_BEACON               0x0
	uint32_t                padding2;
	uint32_t                magic4;
	uint32_t                magic5;
/* 02 7f 23 with 00 40 magic seems okay for id purposes */
/* 02 is for some kind of mode ? */
#define ISLSM_TX_FRAME_MAGIC4_MGMT	0x7f020000	/* 0x7f000000, other
							 * form with 00 40 as
							 * magic, and 0x23
							 * below (dabe's device) */
#define ISLSM_TX_FRAME_MAGIC5_MGMT	0x23	/* 0x33, other form with 10
						 * 40 as magic, and 7f02 above */
#define ISLSM_TX_FRAME_MAGIC4_PROBE	0x0
#define ISLSM_TX_FRAME_MAGIC5_PROBE	0x0
	/* 4 is the max padding seen */
	uint8_t                 frame_align[];
} __attribute__ ((packed));

#define SIZE_TX_CONTROL_ALLOCDATA sizeof(struct islsm_tx_control_allocdata)
#define FULL_TX_CONTROL_ALLOCDATA SIZE_TX_CONTROL + SIZE_TX_CONTROL_ALLOCDATA
#define TX_MAX_PADDING 4

#define ISLSM_SIZE_STATS 0x24

/*
 * eeprom readback packet
 */
struct islsm_control_eeprom {
	uint16_t                offset;
	uint16_t                len;
	char                    data[];
} __attribute__ ((packed));

#define SIZE_CONTROL_EEPROM sizeof(struct islsm_control_eeprom)
#define FULL_CONTROL_EEPROM SIZE_TX_CONTROL + SIZE_TX_CONTROL_ALLOCDATA

/*
 * packet reporting successfull frequency setting
 */
struct islsm_control_freqchange {
	uint16_t                padding;
	uint16_t                frequency;
} __attribute__ ((packed));

/*
 * packet sent when a data packet is freed
 */
struct islsm_control_queueemptied {
	uint16_t                status;
/* i'll have to make sure of this */
#define PKT_STATUS_OK        0x100
#define PKT_STATUS_NOTACKED  0x1
	uint16_t                ack_strength;
	/* the device takes care of the sequence control field
	   in the packet. Here is what it filled it with */
	uint16_t                sequence;
	/* this is, i think another field filled in by the device.
	   duration / ID field, maybe ? Seems to be field 0x22-0x23
	   repeated */
	uint16_t                unknown;
} __attribute__ ((packed));

/*
 * packet received, statistics
 */

struct islsm_control_stats {
	uint32_t                rx_pkt;
	uint32_t                stat1;	/* counter */
	uint32_t                stat2;	/* counter */
	uint32_t                stat3;	/* counter */
	uint32_t                stat4;
	uint32_t                stat5;
	uint32_t                timestamp;	/* in microseconds, see rx packet */
	uint32_t                stat6;
	uint32_t                noise;	/* noise ? -- i'm not sure, anyone checks this ? */
} __attribute__ ((packed));

#endif				/* _HAVE_PROTOCOL_H */
