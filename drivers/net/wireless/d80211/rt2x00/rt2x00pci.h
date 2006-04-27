/*
	Copyright (C) 2004 - 2006 rt2x00 SourceForge Project
	<http://rt2x00.serialmonkey.com>

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation; either version 2 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, write to the
	Free Software Foundation, Inc.,
	59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

/*
	Module: rt2x00
	Abstract: rt2x00 global information.
	Supported chipsets: rt2400, rt2500, rt2561, rt2561s & rt2661.
 */

#ifndef RT2X00PCI_H
#define RT2X00PCI_H

/*
 * Register defines.
 * When register access attempts should be repeated
 * only REGISTER_BUSY_COUNT attempts with a delay
 * of REGISTER_BUSY_DELAY us should be taken.
 */
#define REGISTER_BUSY_COUNT		5
#define REGISTER_BUSY_DELAY		100

/*
 * EEPROM operation defines.
 */
#define EEPROM_WIDTH_93C46		6
#define EEPROM_WIDTH_93C66		8
#define EEPROM_WRITE_OPCODE		0x05
#define EEPROM_READ_OPCODE		0x06

/*
 * HW button structure.
 */
#ifdef CONFIG_RT2X00_BUTTON
#include <acpi/acpi_bus.h>

struct rt2x00_button{
	/*
	 * ACPI device for generation of ACPI events.
	 */
	struct acpi_device			acpi_dev;

	/*
	 * Timer for register polling.
	 */
	struct timer_list			poll_timer;

	/*
	 * Timer delay.
	 */
	short					poll_delay;

	/*
	 * Current status of button.
	 */
	short					button_status:1;
	short					active_poll:1;
	short					__pad:14;
} __attribute__ ((packed));
#endif /* CONFIG_RT2X00_BUTTON */

/*
 * data_entry
 * The data ring is a list of data entries.
 * Each entry holds a reference to the descriptor
 * and the data buffer. For TX rings the reference to the
 * sk_buff of the packet being transmitted is also stored here.
 */
struct data_entry{
	/*
	 * sk_buff for the packet which is being transmitted
	 * in this entry (Only used with TX related rings).
	 */
	struct sk_buff			*skb;

	/*
	 * Store a ieee80211_tx_status structure in each
	 * ring entry, this will optimize the txdone
	 * handler.
	 */
	struct ieee80211_tx_status	tx_status;

	/*
	 * Descriptor address for this entry.
	 */
	void				*desc_addr;

	/*
	 * Data address for this entry.
	 */
	void				*data_addr;
	dma_addr_t			data_dma;
} __attribute__ ((packed));

/*
 * Device specific structure.
 */
struct rt2x00_pci{
	/*
	 * Device flags.
	 */
	unsigned int				flags;

	/*
	 * PCI device structure.
	 */
	struct pci_dev				*pci_dev;

#ifdef CONFIG_RT2X00_BUTTON
	struct rt2x00_button			button;
#endif /* CONFIG_RT2X00_BUTTON */

	/*
	 * IEEE80211 Configuration block.
	 */
	struct ieee80211_hw			hw;

	/*
	 * Chipset identification.
	 */
	struct _rt2x00_chip			chip;

	/*
	 * RF values for channel switching.
	 */
	u32					rf1;
	u32					rf3;
	u32					rf4;

	/*
	 * csr_addr
	 * Base address of device registers.
	 */
	void __iomem				*csr_addr;

	/*
	 * Queue for deferred interrupt work.
	 */
	struct workqueue_struct		*workqueue;

	/*
	 * Interface identication required for requesting beacons
	 * from dscape stack.
	 */
	int					interface_id;

	/*
	 * Current working mode.
	 */
	int					type;

	/*
	 * EEPROM bus width.
	 */
	u8					eeprom_width;

	/*
	 * Led status
	 */
	u8					led_mode;

	/*
	 * False CCA counter. (for rt2400pci).
	 */
	u8					false_cca;

	/*
	 * Frequency offset (for rt61pci).
	 */
	u8					freq_offset;

	/*
	 * LED register (for rt61pci).
	 */
	u16					led_reg;

	/*
	 * Alignment
	 */
	u16					__pad;

	/*
	 * EEPROM BBP data.
	 */
	u16					*eeprom;

	/*
	 * Low level statistics which will have
	 * to be kept up to date while device is running.
	 */
	struct ieee80211_low_level_stats	low_level_stats;

	/*
	 * RX configuration information.
	 */
	struct ieee80211_rx_status		rx_params;

	/*
	 * work structure for configuration changes.
	 */
	struct work_struct			config_work;

	/*
	 * Scanning structure and workqueue
	 * required for scheduling scanning requests.
	 */
	struct work_struct			scan_work;
	struct scanning			*scan;

	/*
	 * Data rings for both RX and TX.
	 * The first entries must be the normal TX
	 * rings, followed by a possible ATIM ring
	 * (when atim is used atim_available must be set)
	 * after that the beacon and RX ring follow.
	 */
	struct data_ring			*ring;
} __attribute__ ((packed));

static inline struct data_ring*
rt2x00pci_get_ring(struct rt2x00_pci *rt2x00pci, const int ring)
{
	u8					atim;

	atim = GET_FLAG(rt2x00pci, ATIM_AVAILABLE);

	/*
	 * Check if the rings have been allocated.
	 */
	if (!rt2x00pci->ring)
		return NULL;

	/*
	 * Check for beacon ring, the beacon ring
	 * is located behing the normal TX and, when available
	 * the atim ring.
	 */
	if (ring == IEEE80211_TX_QUEUE_BEACON)
		return &rt2x00pci->ring[rt2x00pci->hw.queues + atim];

	if (ring == IEEE80211_TX_QUEUE_AFTER_BEACON && atim)
		return &rt2x00pci->ring[rt2x00pci->hw.queues];

	/*
	 * Make sure the requested ring does not exceed
	 * the maximum number of rings.
	 */
	if (ring < rt2x00pci->hw.queues)
		return &rt2x00pci->ring[ring];

	return NULL;
}

/*
 * HW button variables & functions.
 * The delay between each poll is set by the module parameter.
 */
#ifdef CONFIG_RT2X00_BUTTON
/*
 * Module parameter.
 */
static short rt2x00_poll_delay = 0;

static inline void
rt2x00pci_button_status(struct rt2x00_pci *rt2x00pci, char status)
{
	struct rt2x00_button	*button = &rt2x00pci->button;

	if (!button->active_poll)
		return;

	if (status != button->button_status) {
		button->button_status = status;
		acpi_bus_generate_event(
			&button->acpi_dev, ACPI_TYPE_EVENT, status);
	}

	button->poll_timer.expires = jiffies + button->poll_delay;

	if (button->active_poll)
		add_timer(&button->poll_timer);
}

static inline void
rt2x00pci_button_start(struct rt2x00_pci *rt2x00pci,
	void (*handler)(unsigned long data))
{
	struct rt2x00_button	*button = &rt2x00pci->button;

	/*
	 * Only enable polling when the user has
	 * set the poll delay module parameter,
	 * and the device contains a hardware button.
	 */
	if(!GET_FLAG(rt2x00pci, HARDWARE_BUTTON) || !rt2x00_poll_delay)
		return;

	strcpy(acpi_device_class(&button->acpi_dev), DRV_NAME "_button");
	strcpy(acpi_device_bid(&button->acpi_dev), DRV_NAME);
	strcpy(acpi_device_name(&button->acpi_dev), DRV_NAME);

	init_timer(&button->poll_timer);

	button->poll_delay = rt2x00_poll_delay * (HZ / 10);
	button->button_status = 0;
	button->active_poll = 1;

	button->poll_timer.function = handler;
	button->poll_timer.data = (unsigned long)rt2x00pci;
	button->poll_timer.expires = jiffies + button->poll_delay;

	add_timer(&button->poll_timer);
}

static inline void
rt2x00pci_button_stop(struct rt2x00_pci *rt2x00pci)
{
	/*
	 * Shutdown poll_timer for hardware button,
	 * make sure only to disable polling when
	 * it was enabled in the first place.
	 */
	if(!rt2x00pci->button.active_poll)
		return;

	rt2x00pci->button.active_poll = 0;
	del_timer_sync(&rt2x00pci->button.poll_timer);
}
#else /* CONFIG_RT2X00_BUTTON */
static inline void rt2x00pci_button_start(struct rt2x00_pci *rt2x00pci,
	int (*handler)(struct rt2x00_pci *rt2x00pci)){}
static inline void rt2x00pci_button_stop(struct rt2x00_pci *rt2x00pci){}
#endif /* CONFIG_RT2X00_BUTTON */

#endif /* RT2X00PCI_H */
