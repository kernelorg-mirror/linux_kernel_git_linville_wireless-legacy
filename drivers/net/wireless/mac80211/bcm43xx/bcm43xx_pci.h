#ifndef BCM43xx_PCI_H_
#define BCM43xx_PCI_H_

#ifdef CONFIG_BCM43XX_MAC80211_PCI

int bcm43xx_pci_init(void);
void bcm43xx_pci_exit(void);

#else /* CONFIG_BCM43XX_MAC80211_PCI */

static inline
int bcm43xx_pci_init(void)
{
	return 0;
}
static inline
void bcm43xx_pci_exit(void)
{
}

#endif /* CONFIG_BCM43XX_MAC80211_PCI */
#endif /* BCM43xx_PCI_H_ */
