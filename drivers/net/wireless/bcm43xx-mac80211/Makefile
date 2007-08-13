# b43 core
b43-y				+= bcm43xx_main.o \
				   bcm43xx_tables.o \
				   bcm43xx_phy.o \
				   bcm43xx_sysfs.o \
				   bcm43xx_leds.o \
				   bcm43xx_xmit.o \
				   bcm43xx_lo.o
# b43 PCMCIA support
b43-$(CONFIG_B43_PCMCIA)	+= bcm43xx_pcmcia.o
# b43 debugging
b43-$(CONFIG_B43_DEBUG)		+= bcm43xx_debugfs.o
# b43 DMA and PIO
b43-$(CONFIG_B43_DMA)		+= bcm43xx_dma.o
b43-$(CONFIG_B43_PIO)		+= bcm43xx_pio.o

obj-$(CONFIG_B43)		+= b43.o
