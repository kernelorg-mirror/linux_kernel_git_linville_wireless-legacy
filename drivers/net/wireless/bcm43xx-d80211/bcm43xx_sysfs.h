#ifndef BCM43xx_SYSFS_H_
#define BCM43xx_SYSFS_H_

#include <linux/list.h>
#include <linux/types.h>
#include <linux/sysfs.h>


struct bcm43xx_sysfs {
	struct bin_attribute file_sprom;
	struct bin_attribute file_interfmode;
	struct bin_attribute file_preamble;
};

struct bcm43xx_private;

int bcm43xx_sysfs_register(struct bcm43xx_private *bcm);
void bcm43xx_sysfs_unregister(struct bcm43xx_private *bcm);

#endif /* BCM43xx_SYSFS_H_ */
