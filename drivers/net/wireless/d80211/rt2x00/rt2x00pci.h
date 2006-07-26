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
#define REGISTER_BUSY_COUNT	5
#define REGISTER_BUSY_DELAY	100

/*
 * EEPROM operation defines.
 */
#define EEPROM_WIDTH_93C46	6
#define EEPROM_WIDTH_93C66	8
#define EEPROM_WRITE_OPCODE	0x05
#define EEPROM_READ_OPCODE	0x06

/*
 * HW button structure.
 */
#ifdef CONFIG_RT2X00_BUTTON
#include <acpi/acpi_bus.h>

struct rt2x00_button {
	/*
	 * ACPI device for generation of ACPI events.
	 */
	struct acpi_device acpi_dev;

	/*
	 * Timer for register polling.
	 */
	struct timer_list poll_timer;

	/*
	 * Timer delay.
	 */
	short poll_delay;

	/*
	 * Current status of button.
	 */
	short button_status:1;
	short active_poll:1;
	short __pad:14;
};
#endif /* CONFIG_RT2X00_BUTTON */

/*
 * data_entry
 * The data ring is a list of data entries.
 * Each entry holds a reference to the descriptor
 * and the data buffer. For TX rings the reference to the
 * sk_buff of the packet being transmitted is also stored here.
 */
struct data_entry {
	/*
	 * Status flag.
	 */
	unsigned int flags;
#define ENTRY_RTS_FRAME		0x00000001

	/*
	 * sk_buff for the packet which is being transmitted
	 * in this entry (Only used with TX related rings).
	 */
	struct sk_buff *skb;

	/*
	 * Store a ieee80211_tx_status structure in each
	 * ring entry, this will optimize the txdone
	 * handler.
	 */
	struct ieee80211_tx_status tx_status;

	/*
	 * Descriptor address for this entry.
	 */
	void *desc_addr;

	/*
	 * Data address for this entry.
	 */
	void *data_addr;
	dma_addr_t data_dma;
};

/*
 * HW button variables & functions.
 * The delay between each poll is set by the module parameter.
 */
#ifdef CONFIG_RT2X00_BUTTON
/*
 * Module parameter.
 */
static short rt2x00_poll_delay = 0;

static inline void rt2x00pci_button_status(struct rt2x00_dev *rt2x00dev,
	char status)
{
	struct rt2x00_button *button = &rt2x00dev->button;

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

static inline void rt2x00pci_button_start(struct rt2x00_dev *rt2x00dev,
	void (*handler)(unsigned long data))
{
	struct rt2x00_button *button = &rt2x00dev->button;

	/*
	 * Only enable polling when the user has
	 * set the poll delay module parameter,
	 * and the device contains a hardware button.
	 */
	if(!GET_FLAG(rt2x00dev, DEVICE_SUPPORT_HW_BUTTON) ||
	   !rt2x00_poll_delay)
		return;

	strcpy(acpi_device_class(&button->acpi_dev), DRV_NAME "_button");
	strcpy(acpi_device_bid(&button->acpi_dev), DRV_NAME);
	strcpy(acpi_device_name(&button->acpi_dev), DRV_NAME);

	init_timer(&button->poll_timer);

	button->poll_delay = rt2x00_poll_delay * (HZ / 10);
	button->button_status = 0;
	button->active_poll = 1;

	button->poll_timer.function = handler;
	button->poll_timer.data = (unsigned long)rt2x00dev;
	button->poll_timer.expires = jiffies + button->poll_delay;

	add_timer(&button->poll_timer);
}

static inline void rt2x00pci_button_stop(struct rt2x00_dev *rt2x00dev)
{
	/*
	 * Shutdown poll_timer for hardware button,
	 * make sure only to disable polling when
	 * it was enabled in the first place.
	 */
	if(!rt2x00dev->button.active_poll)
		return;

	rt2x00dev->button.active_poll = 0;
	del_timer_sync(&rt2x00dev->button.poll_timer);
}
#else /* CONFIG_RT2X00_BUTTON */
static inline void rt2x00pci_button_start(struct rt2x00_dev *rt2x00dev,
	int (*handler)(struct rt2x00_dev *rt2x00dev)){}
static inline void rt2x00pci_button_stop(struct rt2x00_dev *rt2x00dev){}
#endif /* CONFIG_RT2X00_BUTTON */

#endif /* RT2X00PCI_H */
