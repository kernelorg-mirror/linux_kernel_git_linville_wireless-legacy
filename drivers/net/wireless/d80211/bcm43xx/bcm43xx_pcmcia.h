#ifndef BCM43xx_PCMCIA_H_
#define BCM43xx_PCMCIA_H_

struct pcmcia_device;

#ifdef CONFIG_BCM43XX_D80211_PCMCIA

int bcm43xx_pcmcia_init(void);
void bcm43xx_pcmcia_exit(void);
void bcm43xx_pcmcia_suspend(struct pcmcia_device *dev, pm_message_t state);
int bcm43xx_pcmcia_resume(struct pcmcia_device *dev);

#else /* CONFIG_BCM43XX_D80211_PCMCIA */

static inline
int bcm43xx_pcmcia_init(void)
{
	return 0;
}
static inline
void bcm43xx_pcmcia_exit(void)
{
}
static inline
void bcm43xx_pcmcia_suspend(struct pcmcia_device *dev, pm_message_t state)
{
}
static inline
int bcm43xx_pcmcia_resume(struct pcmcia_device *dev)
{
	return 0;
}

#endif /* CONFIG_BCM43XX_D80211_PCMCIA */
#endif /* BCM43xx_PCMCIA_H_ */
