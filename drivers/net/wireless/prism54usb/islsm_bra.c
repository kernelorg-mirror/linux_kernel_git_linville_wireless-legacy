/*
  Copyright 2004, 2005, 2006 Jean-Baptiste Note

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

#include "islsm_bra.h"
#include "islsm_log.h"
#include "isl_sm.h"

/* Intersil's BootRecordArea parsing function.
 *
 * This function should be able to check that the firmware is correct for
 * the device. It also should set the islsm parameters accordingly, maybe
 * looking into this header.
 */
int
islsm_parse_firmware(struct net_device *netdev, void *data, unsigned int len)
{
	unsigned int run_length = 0;
	unsigned int max_offset = len;
	short end = 0;

	FN_ENTER;

	// offset is wrong in case of X2. X2 should accomodate for this
	/* skip the signature of the file */
	run_length += 2 * sizeof (uint32_t);

	/* find the beginning of umac header */
	while (run_length < max_offset) {
		int info = *((uint32_t *) (data + run_length));
		if (info)
			break;
		run_length += sizeof (uint32_t);
	}

	islog(L_FW, "found start of umac description at offset %i\n",
	      run_length);

	while (!end && run_length < max_offset) {
		struct islsm_fw_option *option;
		uint32_t option_magic;
		unsigned int next_option_offset;

		option = (struct islsm_fw_option *) (data + run_length);
		option_magic = le32_to_cpu(option->magic);
		next_option_offset =
		    le32_to_cpu(option->length) * sizeof (uint32_t);
		islog(L_FW, "option magic %08x length %08x flags %04x\n",
		      option_magic, next_option_offset, (option_magic >> 16));

		if (run_length + next_option_offset > max_offset) {
			islog(L_FW, "option too long, aborting\n");
			break;
		}

		switch (option_magic & 0xffff) {
		case LMAC_OPT_1:
			/* should completely abort */
			if (strncmp(option->data, "LM86", 4))
				printk("islsm: opt1 is not a LM86, are you "
				       "trying to upload a non-softmac firmware!?\n");
		case LMAC_OPT_2:
			islog(L_FW, "string option: '%.*s'\n",
			      next_option_offset, (char *) option->data);
			break;

		case LMAC_OPT_FINAL:
			islog(L_FW, "final option\n");
			end = 1;

		case LMAC_OPT_3:
		case LMAC_OPT_4:
		default:
			if (isl_debug & L_FW) {
				printk("option values:\n");
				isl_dump_bytes(option->data,
					       next_option_offset);
			}
		}
		run_length += sizeof (*option) + next_option_offset;
	}

	// we've reached the version string, print it
	if (end)
		islog(L_FW, "firmware version string: '%*.s'\n",
		      FW_VERSION_STRING_LEN, (char *) (data + run_length));

	FN_EXIT1(0);
	return 0;
}

EXPORT_SYMBOL(islsm_parse_firmware);
