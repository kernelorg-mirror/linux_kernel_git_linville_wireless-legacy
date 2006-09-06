/*
 * Sonics Silicon Backplane backend.
 *
 * Copyright (C) 2005-2006 Michael Buesch <mb@bu3sch.de>
 * Copyright (C) 2005 Martin Langer <martin-langer@gmx.de>
 * Copyright (C) 2005 Stefano Brivio <st3@riseup.net>
 * Copyright (C) 2005 Danny van Dyk <kugelfang@gentoo.org>
 * Copyright (C) 2005 Andreas Jaggi <andreas.jaggi@waterwave.ch>
 *
 * Derived from the Broadcom 4400 device driver.
 * Copyright (C) 2002 David S. Miller (davem@redhat.com)
 * Fixed by Pekka Pietikainen (pp@ee.oulu.fi)
 * Copyright (C) 2006 Broadcom Corporation.
 *
 * Licensed under the GNU/GPL. See COPYING for details.
 */

#include <linux/ssb.h>
#include <linux/pci.h>
#include <linux/delay.h>

#include <asm/io.h>


#define SSB_DEBUG	1
#define PFX		"ssb: "


#if SSB_DEBUG
# define dprintk(f, x...)	do { printk(f ,##x); } while (0)
# define assert(expr) \
	do {									\
		if (unlikely(!(expr))) {					\
		printk(KERN_ERR PFX "ASSERTION FAILED (%s) at: %s:%d:%s()\n",	\
			#expr, __FILE__, __LINE__, __FUNCTION__);		\
		}								\
	} while (0)
#else
# define dprintk(f, x...)	do { /* nothing */ } while (0)
# define assert(expr)		do { if (expr) { /* nothing */ } } while (0)
#endif


static struct list_head ssb_list = LIST_HEAD_INIT(ssb_list);
static DEFINE_MUTEX(ssb_list_mutex);


static inline
u16 ssb_raw_read16(struct ssb *ssb, u16 offset)
{
	return readw(ssb->mmio + offset);
}

static inline
u32 ssb_raw_read32(struct ssb *ssb, u16 offset)
{
	return readl(ssb->mmio + offset);
}

static inline
void ssb_raw_write16(struct ssb *ssb, u16 offset, u16 value)
{
	writew(value, ssb->mmio + offset);
}

static inline
void ssb_raw_write32(struct ssb *ssb, u16 offset, u32 value)
{
	writel(value, ssb->mmio + offset);
}

static inline int ssb_pci_read_config32(struct ssb *ssb, int offset,
					u32 *value)
{
	return pci_read_config_dword(ssb->pci_dev, offset, value);
}

static inline int ssb_pci_read_config16(struct ssb *ssb, int offset,
					u16 *value)
{
	return pci_read_config_word(ssb->pci_dev, offset, value);
}

static inline int ssb_pci_write_config32(struct ssb *ssb, int offset,
					 u32 value)
{
	return pci_write_config_dword(ssb->pci_dev, offset, value);
}


static inline u8 ssb_crc8(u8 crc, u8 data)
{
	/* Polynomial:   x^8 + x^7 + x^6 + x^4 + x^2 + 1   */
	static const u8 t[] = {
		0x00, 0xF7, 0xB9, 0x4E, 0x25, 0xD2, 0x9C, 0x6B,
		0x4A, 0xBD, 0xF3, 0x04, 0x6F, 0x98, 0xD6, 0x21,
		0x94, 0x63, 0x2D, 0xDA, 0xB1, 0x46, 0x08, 0xFF,
		0xDE, 0x29, 0x67, 0x90, 0xFB, 0x0C, 0x42, 0xB5,
		0x7F, 0x88, 0xC6, 0x31, 0x5A, 0xAD, 0xE3, 0x14,
		0x35, 0xC2, 0x8C, 0x7B, 0x10, 0xE7, 0xA9, 0x5E,
		0xEB, 0x1C, 0x52, 0xA5, 0xCE, 0x39, 0x77, 0x80,
		0xA1, 0x56, 0x18, 0xEF, 0x84, 0x73, 0x3D, 0xCA,
		0xFE, 0x09, 0x47, 0xB0, 0xDB, 0x2C, 0x62, 0x95,
		0xB4, 0x43, 0x0D, 0xFA, 0x91, 0x66, 0x28, 0xDF,
		0x6A, 0x9D, 0xD3, 0x24, 0x4F, 0xB8, 0xF6, 0x01,
		0x20, 0xD7, 0x99, 0x6E, 0x05, 0xF2, 0xBC, 0x4B,
		0x81, 0x76, 0x38, 0xCF, 0xA4, 0x53, 0x1D, 0xEA,
		0xCB, 0x3C, 0x72, 0x85, 0xEE, 0x19, 0x57, 0xA0,
		0x15, 0xE2, 0xAC, 0x5B, 0x30, 0xC7, 0x89, 0x7E,
		0x5F, 0xA8, 0xE6, 0x11, 0x7A, 0x8D, 0xC3, 0x34,
		0xAB, 0x5C, 0x12, 0xE5, 0x8E, 0x79, 0x37, 0xC0,
		0xE1, 0x16, 0x58, 0xAF, 0xC4, 0x33, 0x7D, 0x8A,
		0x3F, 0xC8, 0x86, 0x71, 0x1A, 0xED, 0xA3, 0x54,
		0x75, 0x82, 0xCC, 0x3B, 0x50, 0xA7, 0xE9, 0x1E,
		0xD4, 0x23, 0x6D, 0x9A, 0xF1, 0x06, 0x48, 0xBF,
		0x9E, 0x69, 0x27, 0xD0, 0xBB, 0x4C, 0x02, 0xF5,
		0x40, 0xB7, 0xF9, 0x0E, 0x65, 0x92, 0xDC, 0x2B,
		0x0A, 0xFD, 0xB3, 0x44, 0x2F, 0xD8, 0x96, 0x61,
		0x55, 0xA2, 0xEC, 0x1B, 0x70, 0x87, 0xC9, 0x3E,
		0x1F, 0xE8, 0xA6, 0x51, 0x3A, 0xCD, 0x83, 0x74,
		0xC1, 0x36, 0x78, 0x8F, 0xE4, 0x13, 0x5D, 0xAA,
		0x8B, 0x7C, 0x32, 0xC5, 0xAE, 0x59, 0x17, 0xE0,
		0x2A, 0xDD, 0x93, 0x64, 0x0F, 0xF8, 0xB6, 0x41,
		0x60, 0x97, 0xD9, 0x2E, 0x45, 0xB2, 0xFC, 0x0B,
		0xBE, 0x49, 0x07, 0xF0, 0x9B, 0x6C, 0x22, 0xD5,
		0xF4, 0x03, 0x4D, 0xBA, 0xD1, 0x26, 0x68, 0x9F,
	};
	return t[crc ^ data];
}

#define SPOFF(offset)	(((offset) - SSB_SPROM_BASE) / sizeof(u16))

static u8 ssb_sprom_crc(const u16 *sprom)
{
	int word;
	u8 crc = 0xFF;

	for (word = 0; word < SSB_SPROMSIZE_WORDS - 1; word++) {
		crc = ssb_crc8(crc, sprom[word] & 0x00FF);
		crc = ssb_crc8(crc, (sprom[word] & 0xFF00) >> 8);
	}
	crc = ssb_crc8(crc, sprom[SPOFF(SSB_SPROM_REVISION)] & 0x00FF);
	crc ^= 0xFF;

	return crc;
}

static void sprom_do_read(struct ssb *ssb, u16 *sprom)
{
	int i;

	for (i = 0; i < SSB_SPROMSIZE_WORDS; i++)
		sprom[i] = ssb_raw_read16(ssb, SSB_SPROM_BASE + (i * 2));
}

static int sprom_do_write(struct ssb *ssb, const u16 *sprom)
{
	int i, err;
	u32 spromctl;

	printk(KERN_INFO PFX "Writing SPROM. Do NOT turn off the power! Please stand by...\n");
	err = ssb_pci_read_config32(ssb, SSB_SPROMCTL, &spromctl);
	if (err)
		goto err_ctlreg;
	spromctl |= SSB_SPROMCTL_WE;
	ssb_pci_write_config32(ssb, SSB_SPROMCTL, spromctl);
	if (err)
		goto err_ctlreg;
	printk(KERN_INFO PFX "[ 0%%");
	msleep(500);
	for (i = 0; i < SSB_SPROMSIZE_WORDS; i++) {
		if (i == SSB_SPROMSIZE_WORDS / 4)
			printk("25%%");
		else if (i == SSB_SPROMSIZE_WORDS / 2)
			printk("50%%");
		else if (i == (SSB_SPROMSIZE_WORDS / 4) * 3)
			printk("75%%");
		else if (i % 2)
			printk(".");
		ssb_raw_write16(ssb, SSB_SPROM_BASE + (i * 2), sprom[i]);
		mmiowb();
		msleep(20);
	}
	err = ssb_pci_read_config32(ssb, SSB_SPROMCTL, &spromctl);
	if (err)
		goto err_ctlreg;
	spromctl &= ~SSB_SPROMCTL_WE;
	err = ssb_pci_write_config32(ssb, SSB_SPROMCTL, spromctl);
	if (err)
		goto err_ctlreg;
	msleep(500);
	printk("100%% ]\n");
	printk(KERN_INFO PFX "SPROM written.\n");

out:
	return err;
err_ctlreg:
	printk(KERN_ERR PFX "Could not access SPROM control register.\n");
	goto out;
}

static int sprom_check_crc(const u16 *sprom)
{
	u8 crc;
	u8 expected_crc;
	u16 tmp;

	crc = ssb_sprom_crc(sprom);
	tmp = sprom[SPOFF(SSB_SPROM_REVISION)] & SSB_SPROM_REVISION_CRC;
	expected_crc = tmp >> SSB_SPROM_REVISION_CRC_SHIFT;
	if (crc != expected_crc)
		return -EPROTO;

	return 0;
}

static void sprom_extract_r1(struct ssb_sprom_r1 *out, const u16 *in)
{
	int i;
	u16 v;

#define SPEX(_outvar, _offset, _mask, _shift)	\
	out->_outvar = ((in[SPOFF(_offset)] & (_mask)) >> (_shift))

	SPEX(pci_spid, SSB_SPROM1_SPID, 0xFFFF, 0);
	SPEX(pci_svid, SSB_SPROM1_SVID, 0xFFFF, 0);
	SPEX(pci_pid, SSB_SPROM1_PID, 0xFFFF, 0);
	for (i = 0; i < 3; i++) {
		v = in[SPOFF(SSB_SPROM1_IL0MAC) + i];
		*(((u16 *)out->il0mac) + i) = cpu_to_be16(v);
	}
	for (i = 0; i < 3; i++) {
		v = in[SPOFF(SSB_SPROM1_ET0MAC) + i];
		*(((u16 *)out->et0mac) + i) = cpu_to_be16(v);
	}
	for (i = 0; i < 3; i++) {
		v = in[SPOFF(SSB_SPROM1_ET1MAC) + i];
		*(((u16 *)out->et1mac) + i) = cpu_to_be16(v);
	}
	SPEX(et0phyaddr, SSB_SPROM1_ETHPHY, SSB_SPROM1_ETHPHY_ET0A, 0);
	SPEX(et1phyaddr, SSB_SPROM1_ETHPHY, SSB_SPROM1_ETHPHY_ET1A,
	     SSB_SPROM1_ETHPHY_ET1A_SHIFT);
	SPEX(et0mdcport, SSB_SPROM1_ETHPHY, SSB_SPROM1_ETHPHY_ET0M, 14);
	SPEX(et1mdcport, SSB_SPROM1_ETHPHY, SSB_SPROM1_ETHPHY_ET1M, 15);
	SPEX(board_rev, SSB_SPROM1_BINF, SSB_SPROM1_BINF_BREV, 0);
	SPEX(country_code, SSB_SPROM1_BINF, SSB_SPROM1_BINF_CCODE,
	     SSB_SPROM1_BINF_CCODE_SHIFT);
	SPEX(antenna_a, SSB_SPROM1_BINF, SSB_SPROM1_BINF_ANTA,
	     SSB_SPROM1_BINF_ANTA_SHIFT);
	SPEX(antenna_bg, SSB_SPROM1_BINF, SSB_SPROM1_BINF_ANTBG,
	     SSB_SPROM1_BINF_ANTBG_SHIFT);
	SPEX(pa0b0, SSB_SPROM1_PA0B0, 0xFFFF, 0);
	SPEX(pa0b1, SSB_SPROM1_PA0B1, 0xFFFF, 0);
	SPEX(pa0b2, SSB_SPROM1_PA0B2, 0xFFFF, 0);
	SPEX(pa1b0, SSB_SPROM1_PA1B0, 0xFFFF, 0);
	SPEX(pa1b1, SSB_SPROM1_PA1B1, 0xFFFF, 0);
	SPEX(pa1b2, SSB_SPROM1_PA1B2, 0xFFFF, 0);
	SPEX(gpio0, SSB_SPROM1_GPIOA, SSB_SPROM1_GPIOA_P0, 0);
	SPEX(gpio1, SSB_SPROM1_GPIOA, SSB_SPROM1_GPIOA_P1,
	     SSB_SPROM1_GPIOA_P1_SHIFT);
	SPEX(gpio2, SSB_SPROM1_GPIOB, SSB_SPROM1_GPIOB_P2, 0);
	SPEX(gpio3, SSB_SPROM1_GPIOB, SSB_SPROM1_GPIOB_P3,
	     SSB_SPROM1_GPIOB_P3_SHIFT);
	SPEX(maxpwr_a, SSB_SPROM1_MAXPWR, SSB_SPROM1_MAXPWR_A, 0);
	SPEX(maxpwr_bg, SSB_SPROM1_MAXPWR, SSB_SPROM1_MAXPWR_BG,
	     SSB_SPROM1_MAXPWR_BG_SHIFT);
	SPEX(itssi_a, SSB_SPROM1_ITSSI, SSB_SPROM1_ITSSI_A, 0);
	SPEX(itssi_bg, SSB_SPROM1_ITSSI, SSB_SPROM1_ITSSI_BG,
	     SSB_SPROM1_ITSSI_BG_SHIFT);
	SPEX(boardflags_lo, SSB_SPROM1_BFLLO, 0xFFFF, 0);
	SPEX(antenna_gain_a, SSB_SPROM1_AGAIN, SSB_SPROM1_AGAIN_A, 0);
	SPEX(antenna_gain_bg, SSB_SPROM1_AGAIN, SSB_SPROM1_AGAIN_BG,
	     SSB_SPROM1_AGAIN_BG_SHIFT);
	for (i = 0; i < 4; i++) {
		v = in[SPOFF(SSB_SPROM1_OEM) + i];
		*(((u16 *)out->oem) + i) = cpu_to_le16(v);
	}
}

static void sprom_extract_r2(struct ssb_sprom_r2 *out, const u16 *in)
{
	int i;
	u16 v;

	SPEX(boardflags_hi, SSB_SPROM2_BFLHI,  0xFFFF, 0);
	SPEX(maxpwr_a_hi, SSB_SPROM2_MAXP_A, SSB_SPROM2_MAXP_A_HI, 0);
	SPEX(maxpwr_a_lo, SSB_SPROM2_MAXP_A, SSB_SPROM2_MAXP_A_LO,
	     SSB_SPROM2_MAXP_A_LO_SHIFT);
	SPEX(pa1lob0, SSB_SPROM2_PA1LOB0, 0xFFFF, 0);
	SPEX(pa1lob1, SSB_SPROM2_PA1LOB1, 0xFFFF, 0);
	SPEX(pa1lob2, SSB_SPROM2_PA1LOB2, 0xFFFF, 0);
	SPEX(pa1hib0, SSB_SPROM2_PA1HIB0, 0xFFFF, 0);
	SPEX(pa1hib1, SSB_SPROM2_PA1HIB1, 0xFFFF, 0);
	SPEX(pa1hib2, SSB_SPROM2_PA1HIB2, 0xFFFF, 0);
	SPEX(ofdm_pwr_off, SSB_SPROM2_OPO, SSB_SPROM2_OPO_VALUE, 0);
	for (i = 0; i < 4; i++) {
		v = in[SPOFF(SSB_SPROM2_CCODE) + i];
		*(((u16 *)out->country_str) + i) = cpu_to_le16(v);
	}
}

static void sprom_extract_r3(struct ssb_sprom_r3 *out, const u16 *in)
{
	out->ofdmapo  = (in[SPOFF(SSB_SPROM3_OFDMAPO) + 0] & 0xFF00) >> 8;
	out->ofdmapo |= (in[SPOFF(SSB_SPROM3_OFDMAPO) + 0] & 0x00FF) << 8;
	out->ofdmapo <<= 16;
	out->ofdmapo |= (in[SPOFF(SSB_SPROM3_OFDMAPO) + 1] & 0xFF00) >> 8;
	out->ofdmapo |= (in[SPOFF(SSB_SPROM3_OFDMAPO) + 1] & 0x00FF) << 8;

	out->ofdmalpo  = (in[SPOFF(SSB_SPROM3_OFDMALPO) + 0] & 0xFF00) >> 8;
	out->ofdmalpo |= (in[SPOFF(SSB_SPROM3_OFDMALPO) + 0] & 0x00FF) << 8;
	out->ofdmalpo <<= 16;
	out->ofdmalpo |= (in[SPOFF(SSB_SPROM3_OFDMALPO) + 1] & 0xFF00) >> 8;
	out->ofdmalpo |= (in[SPOFF(SSB_SPROM3_OFDMALPO) + 1] & 0x00FF) << 8;

	out->ofdmahpo  = (in[SPOFF(SSB_SPROM3_OFDMAHPO) + 0] & 0xFF00) >> 8;
	out->ofdmahpo |= (in[SPOFF(SSB_SPROM3_OFDMAHPO) + 0] & 0x00FF) << 8;
	out->ofdmahpo <<= 16;
	out->ofdmahpo |= (in[SPOFF(SSB_SPROM3_OFDMAHPO) + 1] & 0xFF00) >> 8;
	out->ofdmahpo |= (in[SPOFF(SSB_SPROM3_OFDMAHPO) + 1] & 0x00FF) << 8;

	SPEX(gpioldc_on_cnt, SSB_SPROM3_GPIOLDC, SSB_SPROM3_GPIOLDC_ON,
	     SSB_SPROM3_GPIOLDC_ON_SHIFT);
	SPEX(gpioldc_off_cnt, SSB_SPROM3_GPIOLDC, SSB_SPROM3_GPIOLDC_OFF,
	     SSB_SPROM3_GPIOLDC_OFF_SHIFT);
	SPEX(cckpo_1M, SSB_SPROM3_CCKPO, SSB_SPROM3_CCKPO_1M, 0);
	SPEX(cckpo_2M, SSB_SPROM3_CCKPO, SSB_SPROM3_CCKPO_2M,
	     SSB_SPROM3_CCKPO_2M_SHIFT);
	SPEX(cckpo_55M, SSB_SPROM3_CCKPO, SSB_SPROM3_CCKPO_55M,
	     SSB_SPROM3_CCKPO_55M_SHIFT);
	SPEX(cckpo_11M, SSB_SPROM3_CCKPO, SSB_SPROM3_CCKPO_11M,
	     SSB_SPROM3_CCKPO_11M_SHIFT);

	out->ofdmgpo  = (in[SPOFF(SSB_SPROM3_OFDMGPO) + 0] & 0xFF00) >> 8;
	out->ofdmgpo |= (in[SPOFF(SSB_SPROM3_OFDMGPO) + 0] & 0x00FF) << 8;
	out->ofdmgpo <<= 16;
	out->ofdmgpo |= (in[SPOFF(SSB_SPROM3_OFDMGPO) + 1] & 0xFF00) >> 8;
	out->ofdmgpo |= (in[SPOFF(SSB_SPROM3_OFDMGPO) + 1] & 0x00FF) << 8;
}

static int sprom_extract(struct ssb_sprom *out, const u16 *in)
{
	memset(out, 0, sizeof(*out));

	SPEX(revision, SSB_SPROM_REVISION, SSB_SPROM_REVISION_REV, 0);
	SPEX(crc, SSB_SPROM_REVISION, SSB_SPROM_REVISION_CRC,
	     SSB_SPROM_REVISION_CRC_SHIFT);

	if (out->revision == 0)
		return -EOPNOTSUPP;
	if (out->revision >= 1 && out->revision <= 3)
		sprom_extract_r1(&out->r1, in);
	if (out->revision >= 2 && out->revision <= 3)
		sprom_extract_r2(&out->r2, in);
	if (out->revision == 3)
		sprom_extract_r3(&out->r3, in);
	if (out->revision >= 4)
		return -EOPNOTSUPP;

	return 0;
}

int ssb_sprom_read(struct ssb *ssb, struct ssb_sprom *sprom, int force)
{
	int err = -ENOMEM;
	u16 *buf;

	if (ssb->bus != SSB_BUS_PCI)
		return -ENOSYS;

	buf = kcalloc(SSB_SPROMSIZE_WORDS, sizeof(u16), GFP_KERNEL);
	if (!buf)
		goto out;
	sprom_do_read(ssb, buf);
	err = sprom_check_crc(buf);
	if (err) {
		printk(KERN_ERR PFX "Invalid SPROM CRC (corrupt SPROM)\n");
		if (!force)
			goto out_kfree;
	}
	err = sprom_extract(sprom, buf);
	if (err)
		goto out_kfree;

out_kfree:
	kfree(buf);
out:
	return err;
}
EXPORT_SYMBOL_GPL(ssb_sprom_read);


static struct ssb * device_to_ssb(struct device *dev)
{
	struct ssb *ssb = NULL;

	mutex_lock(&ssb_list_mutex);
	list_for_each_entry(ssb, &ssb_list, list) {
		if (&ssb->pci_dev->dev == dev)
			break;
	}
	mutex_unlock(&ssb_list_mutex);

	return ssb;
}

static int sprom2hex(const u16 *sprom, char *buf, size_t buf_len)
{
	int i, pos = 0;

	for (i = 0; i < SSB_SPROMSIZE_WORDS; i++) {
		pos += snprintf(buf + pos, buf_len - pos - 1,
				"%04X", swab16(sprom[i]) & 0xFFFF);
	}
	pos += snprintf(buf + pos, buf_len - pos - 1, "\n");

	return pos + 1;
}

static int hex2sprom(u16 *sprom, const char *dump, size_t len)
{
	char tmp[5] = { 0 };
	int cnt = 0;
	unsigned long parsed;

	if (len < SSB_SPROMSIZE_BYTES * 2)
		return -EINVAL;

	while (cnt < SSB_SPROMSIZE_WORDS) {
		memcpy(tmp, dump, 4);
		dump += 4;
		parsed = simple_strtoul(tmp, NULL, 16);
		sprom[cnt++] = swab16((u16)parsed);
	}

	return 0;
}

static ssize_t ssb_attr_sprom_show(struct device *dev,
				   struct device_attribute *attr,
				   char *buf)
{
	struct ssb *ssb;
	int err = -ENODEV;
	ssize_t count = 0;
	u16 *sprom;

	ssb = device_to_ssb(dev);
	if (!ssb)
		goto out;
	assert(ssb->bus == SSB_BUS_PCI);
	err = -ENOMEM;
	sprom = kcalloc(SSB_SPROMSIZE_WORDS, sizeof(u16), GFP_KERNEL);
	if (!sprom)
		goto out;

	err = -ERESTARTSYS;
	if (mutex_lock_interruptible(&ssb->mutex))
		goto out_kfree;
	sprom_do_read(ssb, sprom);
	mutex_unlock(&ssb->mutex);

	count = sprom2hex(sprom, buf, PAGE_SIZE);
	err = 0;

out_kfree:
	kfree(sprom);
out:
	return (err ? err : count);
}

static ssize_t ssb_attr_sprom_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t count)
{
	struct ssb *ssb;
	int err = -ENODEV;
	u16 *sprom;

	ssb = device_to_ssb(dev);
	if (!ssb)
		goto out;
	assert(ssb->bus == SSB_BUS_PCI);
	err = -ENOMEM;
	sprom = kcalloc(SSB_SPROMSIZE_WORDS, sizeof(u16), GFP_KERNEL);
	if (!sprom)
		goto out;
	err = hex2sprom(sprom, buf, count);
	if (err)
		goto out_kfree;
	err = sprom_check_crc(sprom);
	if (err) {
		err = -EINVAL;
		goto out_kfree;
	}

	err = -ERESTARTSYS;
	if (mutex_lock_interruptible(&ssb->suspend_mutex))
		goto out_kfree;
	err = ssb->device_suspend(ssb);
	if (err)
		goto out_unlock_susp;
	err = -ERESTARTSYS;
	if (mutex_lock_interruptible(&ssb->mutex))
		goto out_unlock_susp;
	err = sprom_do_write(ssb, sprom);
	mutex_unlock(&ssb->mutex);
	err = ssb->device_resume(ssb);
	if (err)
		goto out_unlock_susp;
out_unlock_susp:
	mutex_unlock(&ssb->suspend_mutex);
out_kfree:
	kfree(sprom);
out:
	return (err ? err : count);
}

static DEVICE_ATTR(ssb_sprom, 0600,
		   ssb_attr_sprom_show,
		   ssb_attr_sprom_store);

int ssb_init(struct ssb *ssb,
	     struct pci_dev *pci_dev,
	     void __iomem *mmio,
	     int (*device_suspend)(struct ssb *ssb),
	     int (*device_resume)(struct ssb *ssb))
{
	if (!ssb || !mmio ||
	    !device_suspend || !device_resume)
		return -EINVAL;

	memset(ssb, 0, sizeof(*ssb));
	ssb->pci_dev = pci_dev;
	if (pci_dev)
		ssb->bus = SSB_BUS_PCI;
	else
		ssb->bus = SSB_BUS_SSB;
	ssb->mmio = mmio;
	ssb->device_suspend = device_suspend;
	ssb->device_resume = device_resume;
	mutex_init(&ssb->mutex);
	mutex_init(&ssb->suspend_mutex);
	INIT_LIST_HEAD(&ssb->list);

	mutex_lock(&ssb_list_mutex);
	list_add(&ssb->list, &ssb_list);
	mutex_unlock(&ssb_list_mutex);

	return 0;
}
EXPORT_SYMBOL_GPL(ssb_init);

void ssb_exit(struct ssb *ssb)
{
	mutex_lock(&ssb_list_mutex);
	list_del(&ssb->list);
	mutex_unlock(&ssb_list_mutex);

	mutex_destroy(&ssb->suspend_mutex);
	mutex_destroy(&ssb->mutex);
	kfree(ssb->cores);
}
EXPORT_SYMBOL_GPL(ssb_exit);

int ssb_start(struct ssb *ssb)
{
	int err = 0;

	if (ssb->bus == SSB_BUS_PCI) {
		err = device_create_file(&ssb->pci_dev->dev,
					 &dev_attr_ssb_sprom);
	}

	return err;
}
EXPORT_SYMBOL_GPL(ssb_start);

void ssb_stop(struct ssb *ssb)
{
	if (ssb->bus == SSB_BUS_PCI) {
		device_remove_file(&ssb->pci_dev->dev,
				   &dev_attr_ssb_sprom);
	}
}
EXPORT_SYMBOL_GPL(ssb_stop);

static int ssb_pci_switch_coreidx(struct ssb *ssb, u8 coreidx)
{
	int err;
	int attempts = 0;
	u32 cur_core;

	while (1) {
		err = ssb_pci_write_config32(ssb, SSB_BAR0_WIN,
					     (coreidx * SSB_CORE_SIZE)
					     + 0x18000000);
		if (err)
			goto error;
		err = ssb_pci_read_config32(ssb, SSB_BAR0_WIN,
					    &cur_core);
		if (err)
			goto error;
		cur_core = (cur_core - 0x18000000)
			   / SSB_CORE_SIZE;
		if (cur_core == coreidx)
			break;

		if (attempts++ > SSB_BAR0_MAX_RETRIES)
			goto error;
		udelay(10);
	}
	return 0;
error:
	printk(KERN_ERR PFX "Failed to switch to core %u\n", coreidx);
	return -ENODEV;
}

static int ssb_pci_switch_core(struct ssb *ssb,
			       struct ssb_core *core)
{
	int err;

	dprintk(KERN_INFO PFX "Switching to core %d\n",
		core->index);

	mutex_lock(&ssb->mutex);
	err = ssb_pci_switch_coreidx(ssb, core->index);
	if (!err)
		ssb->current_core = core;
	mutex_unlock(&ssb->mutex);

	return err;
}

static inline
int do_select_core(struct ssb *ssb,
		   struct ssb_core *core,
		   u16 *offset)
{
	int err = 0;

	if (ssb->bus == SSB_BUS_PCI) {
		if (unlikely(core != ssb->current_core))
			err = ssb_pci_switch_core(ssb, core);
	} else {
		assert(ssb->bus == SSB_BUS_SSB);
		*offset += core->index * SSB_CORE_SIZE;
	}

	return err;
}

u16 ssb_read16(struct ssb_core *core, u16 offset)
{
	struct ssb *ssb = core->ssb;

	if (unlikely(do_select_core(ssb, core, &offset)))
		return 0xFFFF;
	return ssb_raw_read16(ssb, offset);
}
EXPORT_SYMBOL_GPL(ssb_read16);

u32 ssb_read32(struct ssb_core *core, u16 offset)
{
	struct ssb *ssb = core->ssb;

	if (unlikely(do_select_core(ssb, core, &offset)))
		return 0xFFFFFFFF;
	return ssb_raw_read32(ssb, offset);
}
EXPORT_SYMBOL_GPL(ssb_read32);

void ssb_write16(struct ssb_core *core, u16 offset, u16 value)
{
	struct ssb *ssb = core->ssb;

	if (unlikely(do_select_core(ssb, core, &offset)))
		return;
	ssb_raw_write16(ssb, offset, value);
}
EXPORT_SYMBOL_GPL(ssb_write16);

void ssb_write32(struct ssb_core *core, u16 offset, u32 value)
{
	struct ssb *ssb = core->ssb;

	if (unlikely(do_select_core(ssb, core, &offset)))
		return;
	ssb_raw_write32(ssb, offset, value);
}
EXPORT_SYMBOL_GPL(ssb_write32);

static int probe_switchcore(struct ssb *ssb, u8 coreidx)
{
	if (ssb->bus == SSB_BUS_PCI)
		return ssb_pci_switch_coreidx(ssb, coreidx);
	assert(ssb->bus == SSB_BUS_SSB);
	return 0;
}

static u32 probe_read32(struct ssb *ssb, u8 current_coreidx,
			u16 offset)
{
	if (ssb->bus == SSB_BUS_SSB)
		offset += current_coreidx * SSB_CORE_SIZE;
	return ssb_raw_read32(ssb, offset);
}

int ssb_probe_cores(struct ssb *ssb,
		    u16 chipid_fallback,
		    const struct ssb_nrcores_elem *nrcores_fallback,
		    size_t nrcores_fb_size)
{
	struct ssb_core *core;
	int err;
	u32 idhi;
	u32 cc, rev;
	u32 tmp;
	int i;

	WARN_ON(ssb->cores);

	err = probe_switchcore(ssb, 0);
	if (err)
		goto error;

	idhi = probe_read32(ssb, 0, SSB_IDHIGH);
	cc = (idhi & SSB_IDHIGH_CC) >> SSB_IDHIGH_CC_SHIFT;
	rev = (idhi & SSB_IDHIGH_RCLO);
	rev |= (idhi & SSB_IDHIGH_RCHI) >> SSB_IDHIGH_RCHI_SHIFT;

	ssb->chipcommon_capabilities = 0;
	ssb->nr_cores = 0;
	if (cc == SSB_CC_CHIPCOMMON) {
		tmp = probe_read32(ssb, 0, SSB_CHIPCOMMON_CHIPID);

		ssb->chip_id = (tmp & SSB_CHIPCOMMON_IDMASK);
		ssb->chip_rev = (tmp & SSB_CHIPCOMMON_REVMASK) >>
				SSB_CHIPCOMMON_REVSHIFT;
		ssb->chip_package = (tmp & SSB_CHIPCOMMON_PACKMASK) >>
				    SSB_CHIPCOMMON_PACKSHIFT;
		if (rev >= 4) {
			ssb->nr_cores = (tmp & SSB_CHIPCOMMON_NRCORESMASK) >>
					SSB_CHIPCOMMON_NRCORESSHIFT;
		}
		tmp = probe_read32(ssb, 0, SSB_CHIPCOMMON_CAP);
		ssb->chipcommon_capabilities = tmp;
	} else {
		u16 revtmp;

		if (chipid_fallback == 0) {
			printk(KERN_ERR PFX "No ChipCommon rev >= 4 present and "
					    "chipid_fallback == 0\n");
			err = -EINVAL;
			goto error;
		}
		ssb->chip_id = chipid_fallback;
		err = ssb_pci_read_config16(ssb, PCI_REVISION_ID, &revtmp);
		if (err)
			goto error;
		ssb->chip_rev = revtmp;
		ssb->chip_package = 0;
	}
	if (!ssb->nr_cores) {
		const struct ssb_nrcores_elem *elem;

		/* Search the fallback array. */
		if (!nrcores_fallback) {
			printk(KERN_ERR PFX "Could not read number of cores from "
					    "ChipCommon and no nrcores_fallback "
					    "available\n");
			err = -EINVAL;
			goto error;
		}
		for (i = 0; i < nrcores_fb_size; i++) {
			elem = &(nrcores_fallback[i]);
			if (elem->chip_id_key == ssb->chip_id) {
				ssb->nr_cores = elem->nr_cores_value;
				break;
			}
		}
	}
	if (!ssb->nr_cores) {
		printk(KERN_ERR PFX "Could not determine number of cores.\n");
		err = -ESRCH;
		goto error;
	}

	err = -ENOMEM;
	ssb->cores = kcalloc(ssb->nr_cores, sizeof(struct ssb_core),
			     GFP_KERNEL);
	if (!ssb->cores)
		goto error;

	for (i = 0; i < ssb->nr_cores; i++) {
		err = probe_switchcore(ssb, i);
		if (err)
			goto error;
		core = &(ssb->cores[i]);

		idhi = probe_read32(ssb, i, SSB_IDHIGH);
		core->cc = (idhi & SSB_IDHIGH_CC) >> SSB_IDHIGH_CC_SHIFT;
		core->rev = (idhi & SSB_IDHIGH_RCLO);
		core->rev |= (idhi & SSB_IDHIGH_RCHI) >> SSB_IDHIGH_RCHI_SHIFT;
		core->vendor = (idhi & SSB_IDHIGH_VC) >> SSB_IDHIGH_VC_SHIFT;
		core->index = i;
		core->ssb = ssb;

		dprintk(KERN_DEBUG PFX "Core %d found: "
				       "cc %04X, rev %02X, vendor %04X\n",
			i, core->cc, core->rev, core->vendor);
	}
	err = 0;

	return err;
error:
	printk(KERN_ERR PFX "Failed to probe cores\n");
	return err;
}
EXPORT_SYMBOL_GPL(ssb_probe_cores);

int ssb_core_is_enabled(struct ssb_core *core)
{
	u32 val;

	val = ssb_read32(core, SSB_TMSLOW);
	val &= SSB_TMSLOW_CLOCK | SSB_TMSLOW_RESET | SSB_TMSLOW_REJECT;

	return (val == SSB_TMSLOW_CLOCK);
}
EXPORT_SYMBOL_GPL(ssb_core_is_enabled);

static void ssb_flush_bus(struct ssb_core *core, u16 dummyreg)
{
	ssb_read32(core, dummyreg); /* dummy read */
	udelay(1);
}

static int ssb_wait_bit(struct ssb_core *core, u16 reg, u32 bitmask,
			int timeout, int set)
{
	int i;
	u32 val;

	for (i = 0; i < timeout; i++) {
		val = ssb_read32(core, reg);
		if (set) {
			if (val & bitmask)
				return 0;
		} else {
			if (!(val & bitmask))
				return 0;
		}
		msleep(1);
	}
	printk(KERN_ERR PFX "Timeout waiting for bitmask %08X on "
			    "register %04X to %s.\n",
	       bitmask, reg, (set ? "set" : "clear"));

	return -ETIMEDOUT;
}

void ssb_core_enable(struct ssb_core *core, u32 core_specific_flags)
{
	u32 val;

	ssb_core_disable(core, core_specific_flags);
	ssb_write32(core, SSB_TMSLOW,
		    SSB_TMSLOW_RESET | SSB_TMSLOW_CLOCK |
		    SSB_TMSLOW_FGC | core_specific_flags);
	ssb_flush_bus(core, SSB_TMSLOW);

	/* Clear SERR if set. This is a hw bug workaround. */
	if (ssb_read32(core, SSB_TMSHIGH) & SSB_TMSHIGH_SERR)
		ssb_write32(core, SSB_TMSHIGH, 0);

	val = ssb_read32(core, SSB_IMSTATE);
	if (val & (SSB_IMSTATE_IBE | SSB_IMSTATE_TO)) {
		val &= ~(SSB_IMSTATE_IBE | SSB_IMSTATE_TO);
		ssb_write32(core, SSB_IMSTATE, val);
	}

	ssb_write32(core, SSB_TMSLOW,
		    SSB_TMSLOW_CLOCK | SSB_TMSLOW_FGC |
		    core_specific_flags);
	ssb_flush_bus(core, SSB_TMSLOW);

	ssb_write32(core, SSB_TMSLOW, SSB_TMSLOW_CLOCK |
		    core_specific_flags);
	ssb_flush_bus(core, SSB_TMSLOW);
}
EXPORT_SYMBOL_GPL(ssb_core_enable);

void ssb_core_disable(struct ssb_core *core, u32 core_specific_flags)
{
	if (ssb_read32(core, SSB_TMSLOW) & SSB_TMSLOW_RESET)
		return;

	ssb_write32(core, SSB_TMSLOW, SSB_TMSLOW_REJECT | SSB_TMSLOW_CLOCK);
	ssb_wait_bit(core, SSB_TMSLOW, SSB_TMSLOW_REJECT, 100, 1);
	ssb_wait_bit(core, SSB_TMSHIGH, SSB_TMSHIGH_BUSY, 100, 0);
	ssb_write32(core, SSB_TMSLOW,
		    SSB_TMSLOW_FGC | SSB_TMSLOW_CLOCK |
		    SSB_TMSLOW_REJECT | SSB_TMSLOW_RESET |
		    core_specific_flags);
	ssb_flush_bus(core, SSB_TMSLOW);

	ssb_write32(core, SSB_TMSLOW,
		    SSB_TMSLOW_REJECT | SSB_TMSLOW_RESET |
		    core_specific_flags);
	ssb_flush_bus(core, SSB_TMSLOW);
}
EXPORT_SYMBOL_GPL(ssb_core_disable);

static u32 ssb_pcie_read(struct ssb_core *core, u32 address)
{
	ssb_write32(core, 0x130, address);
	return ssb_read32(core, 0x134);
}

static void ssb_pcie_write(struct ssb_core *core, u32 address, u32 data)
{
	ssb_write32(core, 0x130, address);
	ssb_write32(core, 0x134, data);
}

static void ssb_pcie_mdio_write(struct ssb_core *core, u8 device,
				u8 address, u16 data)
{
	const u16 mdio_control = 0x128;
	const u16 mdio_data = 0x12C;
	u32 v;
	int i;

	v = 0x80; /* Enable Preamble Sequence */
	v |= 0x2; /* MDIO Clock Divisor */
	ssb_write32(core, mdio_control, v);

	v = (1 << 30); /* Start of Transaction */
	v |= (1 << 28); /* Write Transaction */
	v |= (1 << 17); /* Turnaround */
	v |= (u32)device << 22;
	v |= (u32)address << 18;
	v |= data;
	ssb_write32(core, mdio_data, v);
	udelay(10);
	for (i = 0; i < 10; i++) {
		v = ssb_read32(core, mdio_control);
		if (v & 0x100 /* Trans complete */)
			break;
		msleep(1);
	}
	ssb_write32(core, mdio_control, 0);
}

static void ssb_broadcast_value(struct ssb_core *core,
				u32 address, u32 data)
{
	/* This is for both, PCI and ChipCommon core, so be careful. */
	BUILD_BUG_ON(SSB_PCICORE_BCAST_ADDR != SSB_CHIPCOMMON_BCAST_ADDR);
	BUILD_BUG_ON(SSB_PCICORE_BCAST_DATA != SSB_CHIPCOMMON_BCAST_DATA);

	ssb_write32(core, SSB_PCICORE_BCAST_ADDR, address);
	ssb_flush_bus(core, 0x0);
	ssb_write32(core, SSB_PCICORE_BCAST_DATA, data);
	ssb_flush_bus(core, 0x0);
}

static void ssb_pcicore_commit_settings(struct ssb_core *pci_core,
					struct ssb_core *chipcommon_core)
{
	struct ssb_core *core;

	core = chipcommon_core ? : pci_core;
	assert(core);
	/* This forces an update of the cached registers. */
	ssb_broadcast_value(core, 0xFD8, 0);
}

int ssb_cores_connect(struct ssb *ssb, u32 coremask)
{
	struct ssb_core *pci_core = NULL;
	struct ssb_core *chipcommon_core = NULL;
	u32 value, tmp;
	int i, err = -ENODEV;

	for (i = 0; i < ssb->nr_cores; i++) {
		if (ssb->cores[i].cc == SSB_CC_PCI ||
		    ssb->cores[i].cc == SSB_CC_PCIE)
			pci_core = &(ssb->cores[i]);
		else if (ssb->cores[i].cc == SSB_CC_CHIPCOMMON)
			chipcommon_core = &(ssb->cores[i]);
	}
	if (!pci_core) {
		printk(KERN_ERR PFX "ssb_cores_connect(): "
				    "no PCI core found\n");
		goto out;
	}

	if ((pci_core->rev >= 6) || (pci_core->cc == SSB_CC_PCIE)) {
		err = ssb_pci_read_config32(ssb, SSB_PCI_IRQMASK, &value);
		if (err)
			goto out;
		value |= coremask << 8;
		err = ssb_pci_write_config32(ssb, SSB_PCI_IRQMASK, value);
		if (err)
			goto out;
	} else {
		err = -EINVAL;
		value = ssb_read32(pci_core, SSB_INTVEC);
		for (i = 0; i < (sizeof(coremask) * 8); i++) {
			if (coremask & (1 << i)) {
				if (i >= ssb->nr_cores)
					goto out;
				tmp = ssb_read32(&ssb->cores[i],
						 SSB_TPSFLAG);
				tmp &= SSB_TPSFLAG_BPFLAG;
				value |= tmp;
			}
		}
		ssb_write32(pci_core, SSB_INTVEC, value);
	}
	if (pci_core->cc == SSB_CC_PCI) {
		value = ssb_read32(pci_core, SSB_PCICORE_TRANS2);
		value |= SSB_PCICORE_TRANS2_PREF;
		value |= SSB_PCICORE_TRANS2_BURST;
		ssb_write32(pci_core, SSB_PCICORE_TRANS2, value);
		if (pci_core->rev < 5) {
			value = ssb_read32(pci_core, SSB_IMCFGLO);
			value &= ~SSB_IMCFGLO_SERTO;
			value |= 2;
			value &= ~SSB_IMCFGLO_REQTO;
			value |= 3 << SSB_IMCFGLO_REQTO_SHIFT;
			ssb_write32(pci_core, SSB_IMCFGLO, value);
			ssb_pcicore_commit_settings(pci_core,
						    chipcommon_core);
		} else if (pci_core->rev >= 11) {
			value = ssb_read32(pci_core, SSB_PCICORE_TRANS2);
			value |= SSB_PCICORE_TRANS2_MRM;
			ssb_write32(pci_core, SSB_PCICORE_TRANS2, value);
		}
	} else {
		assert(pci_core->cc == SSB_CC_PCIE);
		if ((pci_core->rev == 0) || (pci_core->rev == 1)) {
			/* TLP Workaround register. */
			value = ssb_pcie_read(pci_core, 0x4);
			value |= 0x8;
			ssb_pcie_write(pci_core, 0x4, value);
		}
		if (pci_core->rev == 0) {
			const u8 serdes_rx_device = 0x1F;

			ssb_pcie_mdio_write(pci_core, serdes_rx_device,
					    2 /* Timer */, 0x8128);
			ssb_pcie_mdio_write(pci_core, serdes_rx_device,
					    6 /* CDR */, 0x0100);
			ssb_pcie_mdio_write(pci_core, serdes_rx_device,
					    7 /* CDR BW */, 0x1466);
		} else if (pci_core->rev == 1) {
			/* DLLP Link Control register. */
			value = ssb_pcie_read(pci_core, 0x100);
			value |= 0x40;
			ssb_pcie_write(pci_core, 0x100, value);
		}
	}
out:
	return err;
}
EXPORT_SYMBOL_GPL(ssb_cores_connect);


MODULE_DESCRIPTION("Sonics Silicon Backplane driver");
MODULE_LICENSE("GPL");
