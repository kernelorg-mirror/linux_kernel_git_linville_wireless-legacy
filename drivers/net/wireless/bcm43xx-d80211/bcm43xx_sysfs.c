/*

  Broadcom BCM43xx wireless driver

  SYSFS support routines

  Copyright (c) 2006 Michael Buesch <mbuesch@freenet.de>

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

#include "bcm43xx_sysfs.h"
#include "bcm43xx.h"
#include "bcm43xx_main.h"
#include "bcm43xx_radio.h"

#include <linux/capability.h>


#define GENERIC_FILESIZE	64


static int get_integer(const char *buf, size_t count)
{
	char tmp[10 + 1] = { 0 };
	int ret = -EINVAL;

	if (count == 0)
		goto out;
	count = min(count, (size_t)10);
	memcpy(tmp, buf, count);
	ret = simple_strtol(tmp, NULL, 10);
out:
	return ret;
}

static int get_boolean(const char *buf, size_t count)
{
	if (count != 0) {
		if (buf[0] == '1')
			return 1;
		if (buf[0] == '0')
			return 0;
		if (count >= 4 && memcmp(buf, "true", 4) == 0)
			return 1;
		if (count >= 5 && memcmp(buf, "false", 5) == 0)
			return 0;
		if (count >= 3 && memcmp(buf, "yes", 3) == 0)
			return 1;
		if (count >= 2 && memcmp(buf, "no", 2) == 0)
			return 0;
		if (count >= 2 && memcmp(buf, "on", 2) == 0)
			return 1;
		if (count >= 3 && memcmp(buf, "off", 3) == 0)
			return 0;
	}
	return -EINVAL;
}

static ssize_t bcm43xx_sysfs_read_interfmode(struct kobject *kobj,
					     char *buf, loff_t off,
					     size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	unsigned long flags;
	int err;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);

	switch (bcm->current_core->radio->interfmode) {
	case BCM43xx_RADIO_INTERFMODE_NONE:
		strncpy(buf, "0 (No Interference Mitigation)\n", count);
		break;
	case BCM43xx_RADIO_INTERFMODE_NONWLAN:
		strncpy(buf, "1 (Non-WLAN Interference Mitigation)\n", count);
		break;
	case BCM43xx_RADIO_INTERFMODE_MANUALWLAN:
		strncpy(buf, "2 (WLAN Interference Mitigation)\n", count);
		break;
	default:
		assert(0);
	}
	err = 0;

	spin_unlock_irqrestore(&bcm->lock, flags);
	return err ? err : count;
}

static ssize_t bcm43xx_sysfs_write_interfmode(struct kobject *kobj,
					      char *buf, loff_t off,
					      size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	unsigned long flags;
	int err;
	int mode;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	mode = get_integer(buf, count);
	switch (mode) {
	case 0:
		mode = BCM43xx_RADIO_INTERFMODE_NONE;
		break;
	case 1:
		mode = BCM43xx_RADIO_INTERFMODE_NONWLAN;
		break;
	case 2:
		mode = BCM43xx_RADIO_INTERFMODE_MANUALWLAN;
		break;
	case 3:
		mode = BCM43xx_RADIO_INTERFMODE_AUTOWLAN;
		break;
	default:
		printk(KERN_ERR PFX "interfmode allowed parameters are: "
				    "0 => None,  1 => Non-WLAN,  2 => WLAN,  "
				    "3 => Auto-WLAN\n");
		return -EINVAL;
	}

	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);

	err = bcm43xx_radio_set_interference_mitigation(bcm, mode);
	if (err) {
		printk(KERN_ERR PFX "Interference Mitigation not "
				    "supported by device\n");
	}

	spin_unlock_irqrestore(&bcm->lock, flags);

	return err ? err : count;
}

static ssize_t bcm43xx_sysfs_read_preamble(struct kobject *kobj,
					   char *buf, loff_t off,
					   size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	unsigned long flags;
	int err;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);

	if (bcm->short_preamble)
		strncpy(buf, "1 (Short Preamble enabled)\n", count);
	else
		strncpy(buf, "0 (Short Preamble disabled)\n", count);

	err = 0;
	spin_unlock_irqrestore(&bcm->lock, flags);

	return err ? err : count;
}

static ssize_t bcm43xx_sysfs_write_preamble(struct kobject *kobj,
					    char *buf, loff_t off,
					    size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	unsigned long flags;
	int err;
	int value;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	value = get_boolean(buf, count);
	if (value < 0)
		return value;
	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);

	bcm->short_preamble = !!value;

	err = 0;
	spin_unlock_irqrestore(&bcm->lock, flags);

	return err ? err : count;
}

static ssize_t bcm43xx_sysfs_read_sprom(struct kobject *kobj,
					char *buf, loff_t off,
					size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	u16 *sprom;
	unsigned long flags;
	int i, err;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	if (count != BCM43xx_SPROM_SIZE * sizeof(*sprom))
		return -EINVAL;
	sprom = kmalloc(BCM43xx_SPROM_SIZE * sizeof(*sprom),
			GFP_KERNEL);
	if (!sprom)
		return -ENOMEM;
	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);
	err = bcm43xx_sprom_read(bcm, sprom);
	if (!err) {
		for (i = 0; i < BCM43xx_SPROM_SIZE; i++) {
			buf[i * 2] = sprom[i] & 0x00FF;
			buf[i * 2 + 1] = (sprom[i] & 0xFF00) >> 8;
		}
	}
	spin_unlock_irqrestore(&bcm->lock, flags);
	kfree(sprom);

	return err ? err : count;
}

static ssize_t bcm43xx_sysfs_write_sprom(struct kobject *kobj,
					 char *buf, loff_t off,
					 size_t count)
{
	struct bcm43xx_private *bcm = kobj_to_bcm43xx(kobj);
	u16 *sprom;
	unsigned long flags;
	int i, err;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (off > 0)
		return 0;

	if (count != BCM43xx_SPROM_SIZE * sizeof(*sprom))
		return -EINVAL;
	sprom = kmalloc(BCM43xx_SPROM_SIZE * sizeof(*sprom),
			GFP_KERNEL);
	if (!sprom)
		return -ENOMEM;
	for (i = 0; i < BCM43xx_SPROM_SIZE; i++) {
		sprom[i] = buf[i * 2] & 0xFF;
		sprom[i] |= ((u16)(buf[i * 2 + 1] & 0xFF)) << 8;
	}
	spin_lock_irqsave(&bcm->lock, flags);
	assert(bcm->initialized);
	err = bcm43xx_sprom_write(bcm, sprom);
	spin_unlock_irqrestore(&bcm->lock, flags);
	kfree(sprom);

	return err ? err : count;
}

static void bcm43xx_sysfs_removefiles(struct bcm43xx_private *bcm)
{
	struct bcm43xx_sysfs *sysfs = &bcm->sysfs;

	sysfs_remove_bin_file(&bcm->kobj, &sysfs->file_preamble);
	sysfs_remove_bin_file(&bcm->kobj, &sysfs->file_interfmode);
	sysfs_remove_bin_file(&bcm->kobj, &sysfs->file_sprom);
}

static int bcm43xx_sysfs_createfiles(struct bcm43xx_private *bcm)
{
	struct bcm43xx_sysfs *sysfs = &bcm->sysfs;
	struct bin_attribute *attr;
	int err;

	attr = &(sysfs->file_sprom);
	attr->attr.name = "sprom";
	attr->attr.owner = THIS_MODULE;
	attr->attr.mode = 0600;
	attr->size = BCM43xx_SPROM_SIZE * 2;
	attr->private = bcm;
	attr->read = bcm43xx_sysfs_read_sprom;
	attr->write = bcm43xx_sysfs_write_sprom;
	err = sysfs_create_bin_file(&bcm->kobj, attr);
	if (err)
		goto out;

	attr = &(sysfs->file_interfmode);
	attr->attr.name = "interference";
	attr->attr.owner = THIS_MODULE;
	attr->attr.mode = 0600;
	attr->size = GENERIC_FILESIZE;
	attr->private = bcm;
	attr->read = bcm43xx_sysfs_read_interfmode;
	attr->write = bcm43xx_sysfs_write_interfmode;
	err = sysfs_create_bin_file(&bcm->kobj, attr);
	if (err)
		goto err_remove_sprom;

	attr = &(sysfs->file_preamble);
	attr->attr.name = "shortpreamble";
	attr->attr.owner = THIS_MODULE;
	attr->attr.mode = 0600;
	attr->size = GENERIC_FILESIZE;
	attr->private = bcm;
	attr->read = bcm43xx_sysfs_read_preamble;
	attr->write = bcm43xx_sysfs_write_preamble;
	err = sysfs_create_bin_file(&bcm->kobj, attr);
	if (err)
		goto err_remove_interfmode;

out:
	return err;

err_remove_interfmode:
	sysfs_remove_bin_file(&bcm->kobj, &sysfs->file_interfmode);
err_remove_sprom:
	sysfs_remove_bin_file(&bcm->kobj, &sysfs->file_sprom);
	goto out;
}

static void bcm43xx_kobj_unregister(struct bcm43xx_private *bcm)
{
	kobject_unregister(&bcm->kobj);
}

static int bcm43xx_kobj_register(struct bcm43xx_private *bcm)
{
	int err;

	err = kobject_set_name(&bcm->kobj, "%s", bcm->net_dev->name);
	if (err)
		goto out;
	bcm->kobj.parent = &(THIS_MODULE->mkobj.kobj);
	err = kobject_register(&bcm->kobj);
	if (err)
		goto out;

	err = 0;
out:
	return err;
}

int bcm43xx_sysfs_register(struct bcm43xx_private *bcm)
{
	int err;

	assert(bcm->initialized);
	err = bcm43xx_kobj_register(bcm);
	if (err)
		goto out;
	err = bcm43xx_sysfs_createfiles(bcm);
	if (err)
		goto err_kobj_unreg;

out:
	return err;
err_kobj_unreg:
	bcm43xx_kobj_unregister(bcm);
	goto out;
}

void bcm43xx_sysfs_unregister(struct bcm43xx_private *bcm)
{
	bcm43xx_sysfs_removefiles(bcm);
	bcm43xx_kobj_unregister(bcm);
}

/* vim: set ts=8 sw=8 sts=8: */
