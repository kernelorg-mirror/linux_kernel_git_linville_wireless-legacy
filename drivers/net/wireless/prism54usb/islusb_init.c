/*
  Copyright 2004 Feyd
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

#include <linux/config.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/module.h>
#include <linux/smp_lock.h>
#include <linux/completion.h>
#include <linux/usb.h>
#include <linux/pci.h>
#include <linux/firmware.h>
#include <linux/isl_38xx.h>
#include <asm/uaccess.h>

// get rid of this here, it's only needed for the alloc_etherdev ?
// #include <linux/netdevice.h>
// #include <linux/etherdevice.h>

#include "islusb_dev.h"
#include "isl_sm.h"
#include "islsm_log.h"

/* I more and more tend to think that those two usb modules should be
   split : one for usb version1, another for usb version 2 */
// #define ISL_USBPCI 1
// #include "islsm_uartpci.h"

// #include "islsm_uartusb.h"

int load_fw;

static const struct usb_device_id p54u_table[] = {
	{USB_DEVICE(0x5041, 0x2234)},	/* Linksys WUSB54G */
	{USB_DEVICE(0x5041, 0x2235)},	/* Linksys WUSB54G Portable */
	{USB_DEVICE(0x1915, 0x2234)},	/* Linksys WUSB54G OEM */
	{USB_DEVICE(0x1915, 0x2235)},	/* Linksys WUSB54G Portable OEM */
	{USB_DEVICE(0x0506, 0x0a11)},	/* 3COM 3CRWE254G72 */
	{USB_DEVICE(0x2001, 0x3701)},	/* DLink DWL-G120 Spinnaker */
	{USB_DEVICE(0x2001, 0x3703)},	/* DLink DWL-G122 */
	{USB_DEVICE(0x0cde, 0x0006)},	/* Medion 40900, Roper Europe */
	{USB_DEVICE(0x0846, 0x4200)},	/* Netgear WG121 */
	{USB_DEVICE(0x0846, 0x4210)},	/* Netgear WG121 the second ? */
	{USB_DEVICE(0x0846, 0x4220)},	/* Netgear WG111 */
	{USB_DEVICE(0x0707, 0xee06)},	/* SMC 2862W-G */
	{USB_DEVICE(0x124a, 0x4023)},	/* Shuttle PN15, Airvast WM168g, IOGear GWU513 */
	{USB_DEVICE(0x083a, 0x4501)},	/* Accton 802.11g WN4501 USB */
	{USB_DEVICE(0x083a, 0x4502)},	/* Siemens Gigaset USB Adapter */

/* Version 2 devices, experimental support */
	{USB_DEVICE(0x0846, 0x4240)},	/* Netgear WG111, recent version */
	{USB_DEVICE(0x0cde, 0x0008)},	/* Sagem XG703A */
	{USB_DEVICE(0x1435, 0x0427)},	/* Inventel UR054G */
	{USB_DEVICE(0x0BF8, 0x1009)},   /* FUJITSU E-5400 USB D1700*/

/* Devices from the Tivo driver ; don't know which are second
 * generation and which first generation, but they should be supported */

	{USB_DEVICE(0x09AA, 0x1000)},	/* Spinnaker Proto board */
	{USB_DEVICE(0x413C, 0x8102)},	/* Spinnaker DUT */
	{USB_DEVICE(0x0846, 0x4240)},	/* Netgear WG111 */
	{USB_DEVICE(0x050D, 0x7050)},	/* Belkin F5D7050 ver 1000 */
	{USB_DEVICE(0x0915, 0x2000)},	/* Cohiba Proto board */
	{USB_DEVICE(0x0915, 0x2002)},	/* Cohiba Proto board */
	{USB_DEVICE(0x0572, 0x2000)},	/* Cohiba Proto board */
	{USB_DEVICE(0x0572, 0x2002)},	/* Cohiba Proto board */
	{USB_DEVICE(0x413C, 0x8104)},	/* Cohiba Proto board */
	{USB_DEVICE(0x0D8E, 0x3762)},	/* DLink DWL-G120 Cohiba */
	{}
};

static const struct p54u_pipe_desc p54u_pipes[] = {
	{P54U_PIPE_DATA, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_MGMT, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_BRG, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_DEV, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_DATA | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_MGMT | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_3 | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_4 | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_BRG | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_DEV | USB_DIR_IN, USB_ENDPOINT_XFER_BULK},
	{P54U_PIPE_INT | USB_DIR_IN, USB_ENDPOINT_XFER_INT},
};

MODULE_DESCRIPTION("Prism54 USB Driver");
MODULE_AUTHOR
    ("Feyd <feyd@seznam.cz>, Jean-Baptiste Note <jean-baptiste.note@m4x.org>");
MODULE_LICENSE("GPL");
MODULE_DEVICE_TABLE(usb, p54u_table);
// MODULE_PARM(load_fw, "i");
// MODULE_PARM_DESC(load_fw, " Load firmware on probe (1) or open (0)");

static void
islusb_mdelay(int ms)
{
	int t = (ms * HZ + 500) / 1000;

	if (!t && ms)
		t = 1;

	set_current_state(TASK_UNINTERRUPTIBLE);
	while (t) {
		//printk("t: %i\n", t);
		t = schedule_timeout(t);
	}

	return;
}

static int
p54u_reset_pipe(struct usb_device *usbdev, int addr)
{
	int err = 0;

	FN_ENTER;
	islog(L_FUNC, "resetting pipe %02x\n", addr);

	switch (addr) {
	case P54U_PIPE_DATA:
	case P54U_PIPE_MGMT:
	case P54U_PIPE_BRG:
		err = usb_clear_halt(usbdev, usb_sndbulkpipe(usbdev, addr));
		break;
	case P54U_PIPE_BRG | USB_DIR_IN:
	case P54U_PIPE_DATA | USB_DIR_IN:
	case P54U_PIPE_MGMT | USB_DIR_IN:
		err = usb_clear_halt(usbdev, usb_rcvbulkpipe(usbdev, addr));
		break;
	case P54U_PIPE_INT | USB_DIR_IN:
		err = usb_clear_halt(usbdev, usb_rcvintpipe(usbdev, addr));
		break;
	default:
		break;
	}
	FN_EXIT1(err);
	return err;
}

static int __attribute__ ((unused))
p54u_reset_pipes(struct p54u *p54u)
{
	struct usb_device *usbdev = p54u->usbdev;

	(void) p54u_reset_pipe(usbdev, P54U_PIPE_DEV | USB_DIR_IN);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_DEV);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_BRG | USB_DIR_IN);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_BRG);

	(void) p54u_reset_pipe(usbdev, P54U_PIPE_INT | USB_DIR_IN);

	(void) p54u_reset_pipe(usbdev, P54U_PIPE_DATA | USB_DIR_IN);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_DATA);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_MGMT | USB_DIR_IN);
	(void) p54u_reset_pipe(usbdev, P54U_PIPE_MGMT);

	return 0;
}

int
p54u_alloc_buffers(struct p54u *p54u)
{
	struct usb_interface *interface = p54u->interface;
	struct usb_host_interface *iface_desc = &interface->altsetting[0];
	struct usb_endpoint_descriptor *desc;
	int err = 0, i;

	FN_ENTER;

	for (i = 0; i < iface_desc->desc.bNumEndpoints; ++i) {
		desc = &iface_desc->endpoint[i].desc;
		switch (desc->bEndpointAddress) {
		case P54U_PIPE_DATA:
			err = p54u_queue_init(p54u, desc, &p54u->data_tx);
			break;
		case P54U_PIPE_MGMT:
			err = p54u_queue_init(p54u, desc, &p54u->mgmt_tx);
			break;
		case P54U_PIPE_DATA | USB_DIR_IN:
			err = p54u_queue_init(p54u, desc, &p54u->data_rx);
			break;
		case P54U_PIPE_MGMT | USB_DIR_IN:
			err = p54u_queue_init(p54u, desc, &p54u->mgmt_rx);
			break;
		case P54U_PIPE_INT | USB_DIR_IN:
			err = p54u_queue_init(p54u, desc, &p54u->int_rx);
			break;
		default:
			islog(L_DEBUG, "unknown %02x endpoint left alone\n",
			      desc->bEndpointAddress);
			break;
		}
		if (err)
			goto do_err;
	}
	FN_EXIT1(0);
	return 0;

      do_err:
	/* FIXME : free buffers */
	FN_EXIT1(err);
	return err;
}

/* Setup of the PCI interface of the isl chip  */
static inline void
p54u_islpci_setup(struct p54u *p54u)
{
	FN_ENTER;

	/* Enable mmio and busmaster on the device */
	/* the | 0x10000 selects a bus number in type1 cfg
	 * transactions. Here we're selecting bus number one.
	 * However, we're NOT in the case of a type one transaction
	 * whose address's LSB must be one. Is the net2280 interering
	 * here ?
	 */
	p54u_pcicfg_dev_writew(p54u, PCI_COMMAND | 0x10000,
			       (PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER));
	/* to try */
//      p54u_pcicfg_dev_writew(netdev, PCI_COMMAND << 2, (PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER));
//      p54u_pcicfg_dev_writew(netdev, PCI_COMMAND, (PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER));

/*
  in original islsm code :
#define PCI_TRDY_TIMEOUT                        0x40
#define PCI_RETRY_TIMEOUT                       0x41
*/
	/* Set TRDY_TIMEOUT and RETRY_TIMEOUT to 0 */
	p54u_pcicfg_dev_writew(p54u, P54U_TRDY_TIMEOUT | 0x10000, 0);
//      p54u_pcicfg_dev_writew(netdev, P54U_TRDY_TIMEOUT, 0);
//      p54u_pcicfg_dev_writew(netdev, P54U_TRDY_TIMEOUT << 2, 0);

	/* Set base address 0 */
	p54u_pcicfg_dev_writel(p54u, PCI_BASE_ADDRESS_0 | 0x10000,
			       P54U_DEV_BASE);
//      p54u_pcicfg_dev_writel(netdev, PCI_BASE_ADDRESS_0, P54U_DEV_BASE);

	FN_EXIT0;
}

/* this function brings down a possibly running lmac firmware. It also
   brings down a possibly running rom ; for rom communication we should
   take care not to call this. */
static void
p54u_islpci_assert(struct p54u *p54u)
{
	/* Assert wakeup */
	FN_ENTER;
	p54u_dev_writel(p54u, ISL38XX_DEV_INT_REG, ISL38XX_DEV_INT_WAKEUP);
	islusb_mdelay(20);

	/* (see old driver for INT_ABORT definition) */
	p54u_dev_writel(p54u, ISL38XX_DEV_INT_REG, ISL38XX_DEV_INT_ABORT);
	islusb_mdelay(20);
	FN_EXIT0;
}

static void
p54u_romboot(struct p54u *p54u)
{
	u32 reg;
	FN_ENTER;

	/* Disable irqs in case they were not */
	/* not sure which way is okay : net2280_irqdisable or this */
	p54u_dev_writel(p54u, ISL38XX_INT_EN_REG, 0);

	/* Reset the device */
	/* clear the RAMBoot, the CLKRUN and the Reset bit */
	/* we're booting into rom */
	reg = p54u_dev_readl(p54u, ISL38XX_CTRL_STAT_REG);
//      reg &= ~(ISL38XX_CTRL_STAT_RESET | ISL38XX_CTRL_STAT_RAMBOOT);
	reg &=
	    ~(ISL38XX_CTRL_STAT_RESET | ISL38XX_CTRL_STAT_RAMBOOT |
	      ISL38XX_CTRL_STAT_CLKRUN);
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG, reg);
	islusb_mdelay(20);	/* WRITEIO_DELAY */

	/* set the Reset bit without reading the register */
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG,
			reg | ISL38XX_CTRL_STAT_RESET);
	islusb_mdelay(20);	/* WRITEIO_DELAY */

	/* clear the Reset bit */
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG, reg);

	/* wait for the device to reboot */
	islusb_mdelay(100);

	FN_EXIT0;
}

static int
isl_rombot(struct islsm *device)
{
	struct p54u *p54u = P54U_OF_ISLSM(device);
	p54u_romboot(p54u);
	return 0;
}

static inline void
p54u_ramboot(struct p54u *p54u)
{
	u32 reg;

	FN_ENTER;

	/* Reset the device */
	/* clear the RAMBoot, the CLKRUN and the Reset bit */
	/* we're booting into rom */
	reg = p54u_dev_readl(p54u, ISL38XX_CTRL_STAT_REG);
//      reg &= ~(ISL38XX_CTRL_STAT_RESET | ISL38XX_CTRL_STAT_RAMBOOT);
	// very good, I understand better now
	reg &= ~(ISL38XX_CTRL_STAT_RESET | ISL38XX_CTRL_STAT_CLKRUN);
	reg |= ISL38XX_CTRL_STAT_RAMBOOT;
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG, reg);
	islusb_mdelay(20);	/* WRITEIO_DELAY */

	/* set the Reset bit without reading the register */
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG,
			reg | ISL38XX_CTRL_STAT_RESET);
	islusb_mdelay(20);	/* WRITEIO_DELAY */

	/* clear the Reset bit */
	p54u_dev_writel(p54u, ISL38XX_CTRL_STAT_REG, reg);

	/* wait for the device to reboot */
	islusb_mdelay(100);

	FN_EXIT0;
}

/* enables routing of the interrupts to its dedicated endpoint */
static inline void
p54u_net2280_irqdisable(struct p54u *p54u)
{
	FN_ENTER;
	/* See 7.6.5.5 and chapter 9 of net2280 doc */
	/* tell the net2280 that we don't want it to send us interrupts
	   via the interrupt endpoing at all */
	p54u_brg_writel(p54u, NET2280_USBIRQENB1, 0);
//      p54u_brg_writel(p54u, NET2280_USBIRQENB1, NET2280_PCI_INTA_INTERRUPT_ENABLE | NET2280_USB_INTERRUPT_ENABLE);
	/* clear the INTA# interrupt bit in the net2280 */
	p54u_brg_writel(p54u, NET2280_IRQSTAT1, NET2280_PCI_INTA_INTERRUPT);
	FN_EXIT0;
}

static inline void
p54u_net2280_irqenable(struct p54u *p54u)
{
	FN_ENTER;
	/* clear the INTA# interrupt bit in the net2280 */
	p54u_brg_writel(p54u, NET2280_IRQSTAT1, NET2280_PCI_INTA_INTERRUPT);
	/* activate routing of the interrupts to int_rx */
	p54u_brg_writel(p54u, NET2280_USBIRQENB1,
			NET2280_PCI_INTA_INTERRUPT_ENABLE |
			NET2280_USB_INTERRUPT_ENABLE);
	FN_EXIT0;
}

/* flush the (data) endpoints of the net2280 */
static inline void
p54u_net2280_flushep(struct p54u *p54u)
{
	FN_ENTER;
	/* Magic */
	p54u_brg_writel(p54u, NET2280_EPA_STAT, NET2280_FIFO_FLUSH);
	p54u_brg_writel(p54u, NET2280_EPB_STAT, NET2280_FIFO_FLUSH);
	p54u_brg_writel(p54u, NET2280_EPC_STAT, NET2280_FIFO_FLUSH);
	p54u_brg_writel(p54u, NET2280_EPD_STAT, NET2280_FIFO_FLUSH);
	/* why this again ? */
	p54u_brg_writel(p54u, NET2280_EPA_STAT, NET2280_FIFO_FLUSH);
	FN_EXIT0;
}

/* This function only does the initialization needed to communicate
   with the PCI device behind the bridge */
static void
p54u_net2280_init(struct p54u *p54u)
{
	u32 reg, revision;

	FN_ENTER;
	/* Bridge */
	/* Reset the usb<->pci bridge */
	reg = p54u_brg_readl(p54u, NET2280_GPIOCTL);
	if (reg & P54U_BRG_POWER_UP)
		printk(KERN_WARNING
		       "%s: bridge already up, expect problems\n", DRV_NAME);
	//reg = 0x3e;
	//reg |= 0x3e;
	/* power down the bridge */
	p54u_brg_writel(p54u, NET2280_GPIOCTL,
			(reg | P54U_BRG_POWER_DOWN) & ~P54U_BRG_POWER_UP);
	if (p54u->err)
		return;

	islusb_mdelay(100);
	/* power up the bridge */
	p54u_brg_writel(p54u, NET2280_GPIOCTL,
			(reg | P54U_BRG_POWER_UP) & ~P54U_BRG_POWER_DOWN);
	if (p54u->err)
		return;

	islog(L_DEBUG, "%s: Reset bridge done\n", DRV_NAME);
	islusb_mdelay(100);

	/* See 11.5.1 on net2280 doc */
	islog(L_DEBUG, "%s: Magic 1\n", DRV_NAME);
	p54u_brg_writel(p54u, NET2280_DEVINIT,
			NET2280_CLK_30Mhz | NET2280_PCI_ENABLE |
			NET2280_PCI_SOFT_RESET);
	if (p54u->err)
		return;
	islog(L_DEBUG, "%s: Magic 1 done\n", DRV_NAME);
	islusb_mdelay(20);

	/* Enable mmio and busmaster on the bridge */
	islog(L_DEBUG, "%s: setup bridge pci resources\n", DRV_NAME);
	p54u_pcicfg_brg_writew(p54u, PCI_COMMAND,
			       (PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER));

	/* Set base address 0 */
	p54u_pcicfg_brg_writel(p54u, PCI_BASE_ADDRESS_0, NET2280_BASE);

	/* Set PCI_STATUS_REC_MASTER_ABORT (why?) */
	reg = p54u_pcicfg_brg_readw(p54u, PCI_STATUS);
	p54u_pcicfg_brg_writew(p54u, PCI_STATUS,
			       (reg | PCI_STATUS_REC_MASTER_ABORT));

	/* Read revision? */
	revision = p54u_brg_readl(p54u, NET2280_RELNUM);
	islog(L_DEBUG, "%s: Setup bridge pci resources done\n", DRV_NAME);

	/* Magic */
	islog(L_DEBUG, "%s: Magic 2\n", DRV_NAME);
	p54u_brg_writel(p54u, NET2280_EPA_RSP,
			NET2280_CLEAR_NAK_OUT_PACKETS_MODE);
	p54u_brg_writel(p54u, NET2280_EPC_RSP,
			NET2280_CLEAR_NAK_OUT_PACKETS_MODE);
	islog(L_DEBUG, "%s: Magic 2 done\n", DRV_NAME);

	/* Set base address 2 for bridge : where the endpoint fifos are */
	islog(L_DEBUG, "%s: Setup bridge base addr 2\n", DRV_NAME);
	p54u_pcicfg_brg_writel(p54u, PCI_BASE_ADDRESS_2, NET2280_BASE2);
	islog(L_DEBUG, "%s: Setup bridge base addr 2 done\n", DRV_NAME);
}

static int
p54u_setup_rom(struct p54u *p54u)
{
	FN_ENTER;
	/* setup pci communications */
	p54u_net2280_init(p54u);
	p54u_islpci_setup(p54u);
	p54u_net2280_irqdisable(p54u);

	/* maybe the ROM already is booted there */

	/* bring down a possibly running lmac firmware */
	p54u_islpci_assert(p54u);

	p54u_romboot(p54u);

	/* submit the urbs for the int endpoint */
	rx_queue_refill(p54u, &p54u->int_rx);

	/* reenable irqs */
	p54u_net2280_irqenable(p54u);

	FN_EXIT1(0);
	return 0;
}

static int
p54u_reset_dev(struct p54u *p54u)
{
	u32 reg;
	int err;

	FN_ENTER;

	p54u_net2280_irqdisable(p54u);

	/* resets the device. The rom should have control
	 * there. This will raise the CTS irq, which we will not receive
	 * due to the above irqdisable.
	 */
	p54u_romboot(p54u);

	/* at this point we could already do some things with the rom.
	 * I'd like to be able to launch the irq circus right there already.
	 */
	p54u_dev_writel(p54u, ISL38XX_INT_EN_REG, 0);

//      islusb_mdelay(50);

	/* Ack the irqs ourselves. When have they been generated ? --
	 * Could we have disabled them earlier ? *
	 * Basically the irq pending is the CTS. */
	islog(L_DEBUG, "%s: ack irq\n", DRV_NAME);
	reg = p54u_dev_readl(p54u, ISL38XX_INT_IDENT_REG);
	islog(L_DEBUG, "irq register is %x\n", reg);
	p54u_dev_writel(p54u, ISL38XX_INT_ACK_REG, reg);
	if (p54u->err)
		goto do_err;

	FN_EXIT1(0);
	return 0;

      do_err:
	printk(KERN_ERR "%s: reset error: %i\n", DRV_NAME, p54u->err);
	err = p54u->err;
	p54u->err = 0;
	FN_EXIT1(err);
	return err;
}

static int
p54u_reset_dev2(struct p54u *p54u)
{
	static char *init_string = "~~~~";
	void *init_buf;

	FN_ENTER;

	init_buf = kmalloc(strlen(init_string), GFP_KERNEL);

	if (!init_buf)
		return -ENOMEM;

	memcpy(init_buf, init_string, strlen(init_string));

	/* really simple : start the urbs on data pipe,
	   send reinit sequence, and you're all set */
	p54u->err = rx_queue_refill(p54u, &p54u->data_rx);
	p54u->err =
	    p54u_bulk_msg(p54u, P54U_PIPE_DATA, init_buf, strlen(init_string));
	// give him device to respond. Should wait on sem ?
	// NB : that's what joerg's driver does ; wait 100 ms.
	// Bad coders !
	islusb_mdelay(100);
	kfree(init_buf);

	FN_EXIT1(p54u->err);
	return p54u->err;
}

static int
p54u_load_firmware(struct p54u *p54u, const struct firmware *fw_entry)
{
	u32 reg;
	void *data, *fw_buf;
	size_t len;
	int err, i, j;

	FN_ENTER;

	fw_buf = kmalloc(P54U_FW_BLOCK, GFP_KERNEL);
	if (!fw_buf)
		return -ENOMEM;

	/* Firmware */
	data = fw_entry->data;
	i = fw_entry->size;
	j = 0;

	while (i > 0) {
		len = i > P54U_FW_BLOCK ? P54U_FW_BLOCK : i;

		memcpy(fw_buf, data, len);
		p54u->err = p54u_bulk_msg(p54u, P54U_PIPE_DATA, fw_buf, len);

		if (p54u->err) {
			printk(KERN_ERR
			       "%s: error writing firmware block: writen %i of %i.\n",
			       DRV_NAME, j, fw_entry->size);
			goto do_release;
		}

		data += P54U_FW_BLOCK;
		i -= P54U_FW_BLOCK;

		/* Magic */
		p54u_dev_writel(p54u, ISL38XX_DIR_MEM_BASE_REG, 0xc0000f00);
		p54u_dev_writel(p54u, 0x0020 | ISL38XX_DIRECT_MEM_WIN, 0);
		p54u_dev_writel(p54u, 0x0020 | ISL38XX_DIRECT_MEM_WIN, 1);
		p54u_dev_writel(p54u, 0x0024 | ISL38XX_DIRECT_MEM_WIN, len);
		p54u_dev_writel(p54u, 0x0028 | ISL38XX_DIRECT_MEM_WIN,
				j | ISL38XX_DEV_FIRMWARE_ADDRES);

		p54u_dev_writel(p54u, 0x0060, 0x20000000);
		p54u_dev_writel(p54u, 0x0064, len / 4);
		p54u_dev_writel(p54u, 0x0068, 4);
		reg = p54u_dev_readl(p54u, 0x102c);
		if (i > 0)
			p54u_brg_writel(p54u, NET2280_EPA_STAT,
					NET2280_FIFO_FLUSH);
		if (p54u->err) {
			printk("%s: error updating registers: "
			       "writen %i of %i.\n",
			       DRV_NAME, j, fw_entry->size);
			goto do_release;
		}
		j += P54U_FW_BLOCK;

	}

	kfree(fw_buf);
	p54u_ramboot(p54u);

	FN_EXIT1(0);
	return 0;

      do_release:
	printk("%s: firmware load error: %i\n", DRV_NAME, p54u->err);
	err = p54u->err;
	p54u->err = 0;
	kfree(fw_buf);
	FN_EXIT1(err);
	return err;
}

/* the data needs some formatting :
 * escape 0x7e to 0x7d 0x5e
 * escape 0x7d to 0x7d 0x5d
 */
static unsigned
firmware_escape_write_buffer(char *buf, char *data, unsigned int write)
{
	unsigned int i = 0, j = 0;
	char val;
	while (j < write) {
		switch (val = data[i++]) {
		case '~':
			buf[j++] = '}';
			buf[j++] = '^';
			break;
		case '}':
			buf[j++] = '}';
			buf[j++] = ']';
			break;
		default:
			buf[j++] = val;
		}
	}
	/* problem if we escape the last character ! -- we should
	 * rewrite the whole thing to avoid this case... or be able to
	 * pass a carry... Someone fixes this ! */
	BUG_ON(j != write);
	return i;
}

static int
p54u_boot_fw2(struct islsm *islsm)
{
	struct p54u *p54u = P54U_OF_ISLSM(islsm);
	static char *go_string = "y   g\r";
	void *fw_buf;
	/* The bootrom has control */

	FN_ENTER;

	fw_buf = kmalloc(P54U_FW_BLOCK, GFP_KERNEL);
	if (!fw_buf) {
		FN_EXIT1(-ENOMEM);
		return -ENOMEM;
	}

	/* send GO */
	/* maybe 79 is y, e18f is a length, 95 an opcode */
#define JUMP_ADDR 0x8fe19579
//5a61635a
	strcpy(fw_buf, go_string);
	*(u32 *) (fw_buf) = cpu_to_le32(JUMP_ADDR);

	p54u->err = p54u_bulk_msg(p54u, P54U_PIPE_DATA,
				  fw_buf, strlen(go_string));

	/* FIXME : only wait for OK */
	/* wait for OK and g */
	p54u->err = islsm_wait_timeout(islsm, HZ);

	kfree(fw_buf);

	FN_EXIT1(p54u->err);
	return p54u->err;
}

static int
p54u_load_firmware2(struct p54u *p54u, const struct firmware *fw_entry)
{
	void *data, *fw_buf;
	static char *start_string = "~~~~<\r";
	unsigned int length, read, written, remains;

	FN_ENTER;

	fw_buf = kmalloc(P54U_FW_BLOCK, GFP_KERNEL);
	if (!fw_buf) {
		FN_EXIT1(-ENOMEM);
		return -ENOMEM;
	}
	/* this is awfully simple */
	data = fw_entry->data;
	remains = fw_entry->size;

	/* copy the command */
	strcpy(fw_buf, start_string);
	length = strlen(start_string);

	while (remains > 0 && (p54u->err == 0)) {
		written =
		    remains >
		    (P54U_FW_BLOCK - length) ? (P54U_FW_BLOCK -
						length) : remains;
		read =
		    firmware_escape_write_buffer(fw_buf + length, data,
						 written);

		/* directly transfert the data */
		p54u->err = p54u_bulk_msg(p54u, P54U_PIPE_DATA, fw_buf,
					  length + written);

		if (p54u->err) {
			printk(KERN_ERR
			       "%s: error writing firmware block:"
			       "remains %i of %i.\n",
			       DRV_NAME, remains, fw_entry->size);
		}

		data += read;
		remains -= read;
		length = 0;
	}

	kfree(fw_buf);

	/* FIXME : wait for OK */

	islog(L_DEBUG, "%s: send firmware done\n", DRV_NAME);

	FN_EXIT1(p54u->err);
	return p54u->err;
}

#if 0
static int
isl_load_firmware_rom(struct islsm *device)
{
	struct net_device *netdev = NETDEV_OF_ISLSM(device);
	struct p54u *p54u = P54U_OF_ISLSM(device);
	const struct firmware *fw_entry;
	int err;

	err = request_firmware(&fw_entry,
			       device->firmware_name, netdev->class_dev.dev);

	if (err) {
		printk(KERN_ERR "%s: request firmware failed: %i\n",
		       DRV_NAME, err);
		FN_EXIT1(err);
		return err;
	}

	err = p54u_load_firmware2(p54u, fw_entry);
	err = p54u_boot_fw2(device);

	return err;
}
#endif

static int
p54u_boot_fw(struct islsm *islsm)
{
	struct p54u *p54u = P54U_OF_ISLSM(islsm);
	/* The bootrom has control */

	/* now use the new RX queue mechanism */
	//rx_queue_refill(netdev, &p54u->int_rx);
	rx_queue_refill(p54u, &p54u->data_rx);
	rx_queue_refill(p54u, &p54u->mgmt_rx);

	/* enable interrupts at the isl level */
#ifdef PCIUART
	p54u_dev_writel(p54u, ISL38XX_INT_EN_REG,
			ISL38XX_INT_IDENT_INIT |
			ISL38XX_INT_IDENT_PCIUART_CTS |
			ISL38XX_INT_IDENT_PCIUART_DR);
#else
	p54u_dev_writel(p54u, ISL38XX_INT_EN_REG,
			ISL38XX_INT_IDENT_INIT);
#endif

	p54u_net2280_irqenable(p54u);

	/* do a ramboot */

	/* now we're ready. reset the firmware (which has already booted). */
	p54u_dev_writel(p54u, ISL38XX_DEV_INT_REG, ISL38XX_DEV_INT_RESET);

	p54u->err = islsm_wait_timeout(islsm, HZ);
	return p54u->err;
}

static int
isl_load_fw(struct islsm *device)
{
	struct net_device *netdev = NETDEV_OF_ISLSM(device);
	struct p54u *p54u = P54U_OF_ISLSM(device);
	const struct firmware *fw_entry;
	int err;

	err = request_firmware(&fw_entry,
			       device->firmware_name, netdev->class_dev.dev);

	if (err) {
		printk(KERN_ERR
		       "%s: Request firmware failed: %i\n", DRV_NAME, err);
		return err;
	}

	p54u_load_firmware(p54u, fw_entry);
	p54u_boot_fw(device);
	release_firmware(fw_entry);
	return 0;
}

/* kicks the hardware state machine on */
int
p54u_boot(struct net_device *netdev)
{
	struct islsm *islsm = ISLSM_OF_NETDEV(netdev);
	struct p54u *p54u = P54U_OF_NETDEV(netdev);
	const struct firmware *fw_entry;
	int err = 0;
	int try = 0;

	FN_ENTER;

	/* do nothing if we're already up */
	if (p54u->running == 1) {
		FN_EXIT1(0);
		return 0;
	}

	/* Allocations. Here only software can fault */
	p54u->state = P54U_BOOT;

	err = request_firmware(&fw_entry,
			       islsm->firmware_name, netdev->class_dev.dev);

	if (err) {
		printk(KERN_ERR "%s: Request firmware failed: %i\n",
		       DRV_NAME, err);
		FN_EXIT1(err);
		return err;
	}
	// then we should check if we're okay
	// This begs for X2 header generation !
#define X2_LEN 0x10
	(void) islsm_parse_firmware(netdev,
				    (p54u->device_version ==
				     P54U_DEVICE_VER1) ? fw_entry->
				    data : fw_entry->data + X2_LEN,
				    fw_entry->size);

	/* usb operations */
      try_again:
	try++;
	if (!err) {
		if (p54u->device_version == P54U_DEVICE_VER1)
			err = p54u_reset_dev(p54u);
		if (p54u->device_version == P54U_DEVICE_VER2)
			err = p54u_reset_dev2(p54u);
	}

	/* past this point, the bootrom has control (to be checked for
	 * net2280), irqs are disabled at the isl level, enabled at the
	 * net2280 level */

	if (!err) {
		if (p54u->device_version == P54U_DEVICE_VER1)
			err = p54u_load_firmware(p54u, fw_entry);
		if (p54u->device_version == P54U_DEVICE_VER2)
			err = p54u_load_firmware2(p54u, fw_entry);
	}

	/* the firmware has been loaded and booted, now we just
	   enable communication and reset it */
	if (!err) {
		if (p54u->device_version == P54U_DEVICE_VER1)
			err = p54u_boot_fw(islsm);
		else
			err = p54u_boot_fw2(islsm);
	}

	if (err && try <= 3) {
		err = 0;
		p54u->err = 0;
		islusb_mdelay(100);
		goto try_again;
	}

	if (err) {
		printk(KERN_ERR "%s: Boot the device failed: %i\n",
		       DRV_NAME, err);
		goto exit_release_firmware;
	}

	p54u->state = P54U_RUN;
	p54u->running = 1;

      exit_release_firmware:
	release_firmware(fw_entry);
	FN_EXIT1(err);
	return err;
}

/* TODO: Devices only have one setting, and it is fixed. Separate
 * version 1 and version 2 validation
 */
static int
p54u_validate_device(struct usb_interface *interface,
		     const struct usb_device_id *id)
{
	/* We'll check that the device has the required endpoints in at
	 * least one of its alternate configurations. returns -1 in case there's
	 * not, otherwise, the index of the first alternate
	 * configuration which matches what we need */

	struct usb_endpoint_descriptor *epdesc;
	struct usb_host_interface *curint = interface->altsetting;
	unsigned int i, j;
	islog(L_DEBUG, "%s: %i alternate settings for device\n",
	      DRV_NAME, interface->num_altsetting);
	for (i = 0; i < interface->num_altsetting; i++) {
		unsigned int recognized_pipes = 0;

		for (j = 0; j < curint->desc.bNumEndpoints; j++) {
			epdesc = &curint->endpoint[j].desc;
			switch (epdesc->bEndpointAddress) {
			case P54U_PIPE_DATA:
			case P54U_PIPE_MGMT:
			case P54U_PIPE_BRG:
			case P54U_PIPE_DEV:
			case P54U_PIPE_DATA | USB_DIR_IN:
			case P54U_PIPE_MGMT | USB_DIR_IN:
			case P54U_PIPE_BRG | USB_DIR_IN:
			case P54U_PIPE_DEV | USB_DIR_IN:
			case P54U_PIPE_INT | USB_DIR_IN:
				recognized_pipes++;
				islog(L_DEBUG, "%s: recognized endpoint %02x\n",
				      DRV_NAME, epdesc->bEndpointAddress);
				break;
			default:
				islog(L_DEBUG,
				      "%s: unrecognized endpoint %02x\n",
				      DRV_NAME, epdesc->bEndpointAddress);
			}
		}
		if (recognized_pipes >= P54U_PIPE_NUMBER) {
			islog(L_DEBUG,
			      "%s: Alternate setting %i ok for driver\n",
			      DRV_NAME, i);
			return i;
		}
		curint++;
	}
	return -1;
}

/* manages allocation of the netdev and 802.11 resources */
static int
p54u_probe(struct usb_interface *interface, const struct usb_device_id *id)
{
	struct usb_device *usbdev = interface_to_usbdev(interface);
	struct net_device *netdev;
	struct p54u *p54u;
	struct islsm *islsm;
	int error;
	int conf_index;

	usb_get_dev(usbdev);

	islog(L_DEBUG,
	      "%s: Prism54 USB Device Probe (Device number:%d): "
	      "0x%4.4x:0x%4.4x:0x%4.4x\n", DRV_NAME,
	      usbdev->devnum, (int) usbdev->descriptor.idVendor,
	      (int) usbdev->descriptor.idProduct,
	      (int) usbdev->descriptor.bcdDevice);
	islog(L_DEBUG, "%s: Device at %p\n", DRV_NAME, usbdev);
	islog(L_DEBUG, "%s: Descriptor length: %x type: %x\n", DRV_NAME,
	      (int) usbdev->descriptor.bLength,
	      (int) usbdev->descriptor.bDescriptorType);

	conf_index = p54u_validate_device(interface, id);

	// do this allocation elsewhere ?
	netdev = alloc_islsm(sizeof (struct p54u));
	if (!netdev) {
		printk(KERN_ERR "%s: failed to allocate netdevice\n", DRV_NAME);
		return -ENOMEM;
	}

	islsm = ISLSM_OF_NETDEV(netdev);
	p54u = P54U_OF_NETDEV(netdev);

	p54u->interface = interface;
	p54u->usbdev = usbdev;

	SET_MODULE_OWNER(netdev);

	init_MUTEX(&p54u->reg_sem);

	// FIXME
	usb_set_intfdata(interface, islsm);

	/* version-dependent initialization */
	/* we take the hardware up to the point where it is ready to
	   talk to us via the ROM */
	if (conf_index == 0) {
		printk(KERN_INFO
		       "%s: suitable configuration found for net2280 + PCI device\n",
		       DRV_NAME);
		p54u->device_version = P54U_DEVICE_VER1;
		islsm->isl_boot = p54u_boot;
		islsm->isl_tx = tx_submit_ver1;
		islsm->device_tx_header_space = SIZE_NET2280_H;
		islsm->device_version = ISLSM_DEVICE_USB_VER1;

#if 0
		/* (pci-specific) device callbacks */
		islsm->isl_read_pcireg = isl_read_pcireg;
		islsm->isl_write_pcireg = isl_write_pcireg;
		islsm->isl_write_devmem = isl_write_devmem;
		islsm->isl_read_devmem = isl_read_devmem;
#endif
		islsm->isl_romboot = isl_rombot;
		islsm->isl_load_fw = isl_load_fw;

#if 0
		/* uart callbacks */
		islsm->uart_prot_init = uart_prot_init;
		islsm->uart_prot_exit = uart_prot_exit;
		islsm->uart_cts = uart_cts;
#endif

		/* firmware name default */
		strcpy(islsm->firmware_name, P54U_IMAGE_FILE);
	} else {
		printk(KERN_INFO
		       "%s: No suitable configuration found, trying 3887 support\n",
		       DRV_NAME);
		p54u->device_version = P54U_DEVICE_VER2;

		/* some if not all of these should be filled
		   automatically when parsing the firmware */
		islsm->isl_boot = p54u_boot;
		islsm->isl_tx = tx_submit_ver2;
		islsm->device_tx_header_space = 0;
		islsm->device_version = ISLSM_DEVICE_USB_VER2;
		/* possibly maybe */
		islsm->isl_romboot = isl_rombot;
		islsm->isl_load_fw = isl_load_fw;

		/* unknown and probably unavailable */
		islsm->isl_read_pcireg = 0;
		islsm->isl_write_pcireg = 0;
		islsm->isl_write_devmem = 0;
		islsm->isl_read_devmem = 0;

#if 0
		/* uart procotol initialization */
		islsm->uart_prot_init = uartusb_prot_init;
		islsm->uart_prot_exit = uartusb_prot_exit;
		islsm->uart_cts = uartusb_cts;
#endif

		/* firmware name default */
		strcpy(islsm->firmware_name, P54U_IMAGE_FILE_X2);
	}

	error = p54u_alloc_buffers(p54u);

	if (error) {
		printk(KERN_ERR "%s: Failed to allocate buffers", DRV_NAME);
		goto do_cleanup_buf;
	}
	// usb_put_dev(usbdev);
	// I don't know what this means, if this is needed at all...
	SET_NETDEV_DEV(netdev, &interface->dev);

	error = register_islsm(netdev);
	if (error) {
		printk(KERN_ERR "%s: Failed to register islsm\n", DRV_NAME);
		goto do_cleanup_setup;
	}
#ifdef PCIUART
	error = uart_init_dev(islsm);
	if (error)
		goto do_cleanup_uart;
#endif				/* PCIUART */

	/* in case of a version 1 device, we want to setup the net2280
	 * right away and activate the bootrom */
	if (p54u->device_version == P54U_DEVICE_VER1)
		p54u_setup_rom(p54u);

	if (load_fw)
		/* Dont error if it fails, give it chance on open. */
		islsm->isl_boot(netdev);

	return 0;

#ifdef PCIUART
	uart_release_dev(islsm);
      do_cleanup_uart:
#endif				/* PCIUART */
	unregister_islsm(netdev);
	/* FIXME */
      do_cleanup_setup:
	//p54u_free_buffers()
      do_cleanup_buf:
	usb_set_intfdata(interface, NULL);
	free_islsm(netdev);
	usb_put_dev(usbdev);
	return -EIO;
}

static void
p54u_disconnect(struct usb_interface *interface)
{
	struct usb_device *usbdev = interface_to_usbdev(interface);
	struct islsm *islsm = usb_get_intfdata(interface);
	struct p54u *p54u = P54U_OF_ISLSM(islsm);
	struct net_device *netdev = NETDEV_OF_ISLSM(islsm);

	islog(L_DEBUG, "prism54 USB device %i disconnecting\n", islsm->minor);

	unregister_islsm(netdev);
	islog(L_DEBUG, "Stopped software state machines\n");

	// Once the madwifi is detached, there is no bh problem any more
	// so this is okay. Previously there were heavy problems with
	// RUN->INIT transition that left bh disabled when running this.

	if (p54u->running == 1) {
		p54u->state = P54U_SHUTDOWN;
		p54u_queue_destroy(&p54u->data_rx);
		p54u_queue_destroy(&p54u->mgmt_rx);
		p54u_queue_destroy(&p54u->data_tx);
		p54u_queue_destroy(&p54u->mgmt_tx);
		if (p54u->device_version == P54U_DEVICE_VER1)
			p54u_queue_destroy(&p54u->int_rx);
		p54u->running = 0;
		islog(L_DEBUG, "All queues destroyed\n");
	}
#ifdef PCIUART
	uart_release_dev(islsm);
#endif				/* PCIUART */

	usb_set_intfdata(interface, NULL);
	islog(L_DEBUG, "Cleared interface data\n");

	free_islsm(netdev);
	islog(L_DEBUG, "Freed netdevice\n");

	// could be done earlier
	usb_put_dev(usbdev);

	islog(L_DEBUG, "Disconnect complete\n");
}

static struct usb_driver p54u_driver = {
	.owner = THIS_MODULE,
	.name = DRV_NAME,
	.probe = p54u_probe,
	.disconnect = p54u_disconnect,
	.id_table = p54u_table,
};

static int __init
p54u_init(void)
{
	int result;

#ifdef PCIUART
	result = uart_init_module();
	if (result) {
		return result;
	}
#endif

	/* register this driver with the USB subsystem */
	result = usb_register(&p54u_driver);
	if (result) {
		printk(KERN_ERR "%s: usb_register failed, %d\n",
		       DRV_NAME, result);
#ifdef PCIUART
		uart_cleanup_module();
#endif
		return result;
	}

	return 0;
}

static void __exit
p54u_exit(void)
{
	/* deregister this driver with the USB subsystem */
	usb_deregister(&p54u_driver);
#ifdef PCIUART
	uart_cleanup_module();
#endif
}

module_init(p54u_init);
module_exit(p54u_exit);
