#ifndef BCM43xx_PCI_H_
#define BCM43xx_PCI_H_

#include <linux/pm.h>

struct pci_dev *dev;


#ifdef CONFIG_BCM43XX_D80211_PCI

int bcm43xx_pci_init(void);
void bcm43xx_pci_exit(void);
void bcm43xx_pci_suspend(struct pci_dev *dev, pm_message_t state);
int bcm43xx_pci_resume(struct pci_dev *dev);

#else /* CONFIG_BCM43XX_D80211_PCI */

static inline
int bcm43xx_pci_init(void)
{
	return 0;
}
static inline
void bcm43xx_pci_exit(void)
{
}
static inline
void bcm43xx_pci_suspend(struct pci_dev *dev, pm_message_t state)
{
}
static inline
int bcm43xx_pci_resume(struct pci_dev *dev)
{
	return 0;
}

#endif /* CONFIG_BCM43XX_D80211_PCI */
#endif /* BCM43xx_PCI_H_ */
