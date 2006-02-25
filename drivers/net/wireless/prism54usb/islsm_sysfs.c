/*
  Greatly inspired by Samuel Ortiz <samuel.ortiz@nokia.com>

  This file is part of islsm.

  islsm is free software; you can redistribute it and/or modify it under
  the terms of the GNU General Public License as published by the Free
  Software Foundation; either version 2 of the License, or (at your
  option) any later version.

  islsm is distributed in the hope that it will be useful, but WITHOUT
  ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
  FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
  for more details.

  You should have received a copy of the GNU General Public License
  along with islsm; if not, write to the Free Software Foundation, Inc.,
  59 Temple Place, Suite 330, Boston, MA 02111-1307 USA

*/

#include <linux/kernel.h>
#include <linux/device.h>

#include "islsm_sysfs.h"
#include "isl_sm.h"
#include "islsm_log.h"
#include "islsm_protocol.h" /* only for eeprom length */

#ifdef CONFIG_SYSFS

/* firmware name */
static ssize_t islsm_show_fw_name(struct class_device *dev, char *buf)
{
	struct islsm *islsm = ISLSM_OF_CLASSDEV(dev);
	return sprintf(buf, "%.*s\n", ISLSM_FW_NAME_LEN, islsm->firmware_name);
}

static ssize_t islsm_store_fw_name(struct class_device *dev, const char *buf, size_t count)
{
	struct islsm *islsm = ISLSM_OF_CLASSDEV(dev);
	size_t min_len = min( (size_t)ISLSM_FW_NAME_LEN, count);
	char *firmware = islsm->firmware_name;
	/* we're not sure the input buf is zero-padded */
	strncpy(firmware, buf, min_len);
	firmware[min_len] = 0;
	return count;
}

/*
 * EEPROM raw data
 * FIXME: I WANT TO WRITE THE 8K OF DATA !
 */
static ssize_t islsm_dump_eeprom(struct class_device *dev, char *buf)
{
	struct islsm *islsm = ISLSM_OF_CLASSDEV(dev);
	const size_t eeprom_len = min(islsm->eeprom_size, (size_t)PAGE_SIZE);
	u8 *eeprom = islsm->eeprom;

	if (!eeprom)
		return 0;

	memcpy(buf, eeprom, eeprom_len);
	return eeprom_len;
}

/*
 * PDA raw data
 */
static ssize_t islsm_dump_pda(struct class_device *dev, char *buf)
{
	struct islsm *islsm = ISLSM_OF_CLASSDEV(dev);
	const size_t pda_len = min(islsm->pda_length, (size_t)PAGE_SIZE);
	u8 *eeprom = islsm->eeprom;

	if (!eeprom)
		return 0;

	memcpy(buf, eeprom + islsm->pda_offset, pda_len);
	return pda_len;
}

/*
 * Export other interesting stuff...
 */
/* static ssize_t islsm_get_allocstate(struct class_device *dev, char *buf) */
/* { */
/* 	struct islsm *islsm = ISLSM_OF_CLASSDEV(dev); */
/* 	return 0; */
/* } */

/* TODO: get back chopped pda information */

static CLASS_DEVICE_ATTR(fw_name, S_IRUGO | S_IWUSR, islsm_show_fw_name, islsm_store_fw_name);
static CLASS_DEVICE_ATTR(pda, S_IRUGO | S_IWUSR, islsm_dump_pda, NULL);
static CLASS_DEVICE_ATTR(eeprom, S_IRUGO | S_IWUSR, islsm_dump_eeprom, NULL);

/* static CLASS_DEVICE_ATTR(alloc_state, S_IRUGO | S_IWUSR, islsm_get_allocstate, NULL); */

int islsm_sysfs_create_files(struct class_device *dev)
{
	int err;

	islog(L_DEBUG, "Creating islsm sysfs\n");
	err = class_device_create_file(dev, &class_device_attr_fw_name);
	if (err)
		goto out;
	err = class_device_create_file(dev, &class_device_attr_pda);
	if (err)
		goto out;
	err = class_device_create_file(dev, &class_device_attr_eeprom);
	if (err)
		goto out;

 out:
	return err;
}

#endif // CONFIG_SYSFS
