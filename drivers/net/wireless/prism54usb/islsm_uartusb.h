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

#include <linux/smp_lock.h>
#include <linux/delay.h>
#include <linux/usb.h>

#include "islsm_uart.h"
#include "islsm_log.h"
/* FIXME : double include of net2280.h */
//#include "islusb_dev.h"

static void             uart_cts_cb(struct urb *urb, struct pt_regs *regs);
static void             uart_dr_cb(struct urb *urb, struct pt_regs *regs);

static int alloc_uart_urb(struct urb **urb_ref)
{
	void                   *buffer;
	*urb_ref = usb_alloc_urb(0, GFP_KERNEL);
	if (!*urb_ref)
		return -ENOMEM;

	buffer = kmalloc(P54U_MAX_FRAME_SIZE, GFP_KERNEL);
	if (!buffer) {
		usb_free_urb(*urb_ref);
		return -ENOMEM;
	}
	(*urb_ref)->transfer_buffer = buffer;
	(*urb_ref)->transfer_buffer_length = P54U_MAX_FRAME_SIZE;
	return 0;
}

static void free_uart_urb(struct urb **urb_ref)
{
	kfree((*urb_ref)->transfer_buffer);
	usb_free_urb(*urb_ref);
	*urb_ref = 0;
}

static void uartusb_prot_init(struct islsm *islsm)
{
	struct p54u            *p54u = P54U_OF_ISLSM(islsm);
	static char            *interrupt_string = "~";
	void                   *init_buf;
	int                     err;

	FN_ENTER;

	/* FIXME: Empty the standard queues for sending / receiving data
	 * (drain_queue of some sort)
	 */

	init_buf = kmalloc(strlen(interrupt_string), GFP_KERNEL);

	if (!init_buf)
		return;

	/* allocate the urb and buffer structures needed */
	err = alloc_uart_urb(&p54u->cts);
	if (err) {
		FN_EXIT0;
		return;
	}

	err = alloc_uart_urb(&p54u->dr);
	if (err) {
		free_uart_urb(&p54u->cts);
		FN_EXIT0;
		return;
	}

	/* fill the urbs */
	usb_fill_bulk_urb(p54u->cts, p54u->usbdev, p54u->data_tx.endp,
			  p54u->cts->transfer_buffer,
			  p54u->cts->transfer_buffer_length,
			  uart_cts_cb, islsm);

	usb_fill_bulk_urb(p54u->dr, p54u->usbdev, p54u->data_rx.endp,
			  p54u->dr->transfer_buffer,
			  p54u->dr->transfer_buffer_length, uart_dr_cb, islsm);

	/* really simple : start the urbs on data pipe,
	   send reinit sequence, and you're all set */
	/* submitting the DR urb *after* yields a series of ZZZZ;
	   probably to indicate that the endpoint is sleeping ? */

	/* give cts to device by submitting the DR urb */
	usb_submit_urb(p54u->dr, GFP_KERNEL);
	memcpy(init_buf, interrupt_string, strlen(interrupt_string));
	p54u_bulk_msg(p54u, P54U_PIPE_DATA, init_buf, strlen(interrupt_string));
	mdelay(100);

	/* The device should reply to this. */
	kfree(init_buf);

	/* give ourselves CTS */
	islsm->uart.cts = 1;

	FN_EXIT0;
	return;
}

static void uartusb_prot_exit(struct islsm *device)
{
	struct p54u            *p54u = P54U_OF_ISLSM(device);
	/* remove the submitted urbs from the endpoints (CTS and DR) */
	usb_kill_urb(p54u->cts);
	usb_kill_urb(p54u->dr);
}

static void uart_cts_cb(struct urb *urb, struct pt_regs *regs)
{
	struct islsm           *device = (struct islsm *) urb->context;
	uart_instance_t        *uart = &device->uart;
	unsigned long           flags;
	uint32_t                data;

	islog(L_DEBUG, "CTS urb returning\n");

	/* check the urb status */
	if (urb->status) {
		/* bad status */
		islog(L_DEBUG, "Bad CTS urb status\n");
		return;
	}

	if (!uart) {
		/* stray CTS signals can happen when we're opening then
		 * closing the device very fast. We should wait for this
		 * first CTS before returning from uart_prot_init */
		islog(L_DEBUG, "stray CTS signal\n");
		return;
	}

	spin_lock_irqsave(&uart->lock, flags);
	/* copy data to the urb */
	if (uart_inq(uart, &uart->txq) > 0) {
		data = uart_qconsume(uart, &uart->txq);
		spin_unlock_irqrestore(&uart->lock, flags);

		/* escape some special protocol characters */
		/* there may be more, but these seem sufficient
		   per se */

		switch (data) {
		case '~':
			memcpy(urb->transfer_buffer, "}^", 2);
			urb->transfer_buffer_length = 2;
			break;
		case '}':
			memcpy(urb->transfer_buffer, "}]", 2);
			urb->transfer_buffer_length = 2;
			break;
		default:
			memcpy(urb->transfer_buffer, &data, 1);
			urb->transfer_buffer_length = 1;
		}

		/* Give DR <=> resubmit an urb */
		/* what if this fails ? */
		if (usb_submit_urb(urb, GFP_ATOMIC))
			printk(KERN_ERR "islsm: sending CTS urb failed\n");
	} else {
		spin_unlock_irqrestore(&uart->lock, flags);
		/* Device gives us CTS without any data to transmit */
		uart->cts = 1;
	}
}

static void uartusb_cts(struct islsm *device)
{
	struct p54u            *p54u = P54U_OF_ISLSM(device);
	uart_cts_cb(p54u->cts, 0);
}

static void uart_dr_cb(struct urb *urb, struct pt_regs *regs)
{
	struct islsm           *device = (struct islsm *) urb->context;
	uart_instance_t        *uart = &device->uart;
	unsigned long           flags;
	uint8_t                *data;
	int                     i;

	islog(L_DEBUG, "DR urb returning\n");

	/* check the urb status */
	if (urb->status) {
		/* bad status. Should only happend on protocol exit */
		islog(L_DEBUG, "Bad DR urb status\n");
		return;
	}

	if (!uart) {
		islog(L_DEBUG, "stray DR signal\n");
		return;
	}

	data = (uint8_t *) urb->transfer_buffer;

	spin_lock_irqsave(&uart->lock, flags);
	/* copy the data from the urb */
	islog(L_DATA, "received %i bytes\n", urb->actual_length);
	for (i = 0; i < urb->actual_length; i++) {
		if (uart_inq(uart, &uart->rxq) < UARTPCI_RXQSIZE)
			uart_qproduce(uart, &uart->rxq, data[i]);
		else {		/* ENOMEM, too bad, we drop data */
			islog(L_DATA, "Dropping data in DR\n");
			break;
		}
	}
	spin_unlock_irqrestore(&uart->lock, flags);

	/* Give CTS == resubmit urb */
	if (usb_submit_urb(urb, GFP_ATOMIC))
		printk(KERN_ERR "islsm: sending DR urb failed\n");

	/* Activate the bottom halve */
	wake_up_interruptible(&uart->wait);
}
