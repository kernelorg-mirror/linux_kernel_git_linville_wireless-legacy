ssb-driver-chipcommon-y				:= driver_chipcommon/chipcommon.o
ssb-driver-mips-$(CONFIG_SSB_DRIVER_MIPS)	:= driver_mips/mips.o
ssb-driver-pci-y				:= driver_pci/pcicore.o

obj-$(CONFIG_SSB) += ssb.o

ssb-objs	:= core.o pci.o scan.o \
		   $(ssb-driver-chipcommon-y) \
		   $(ssb-driver-mips-y) \
		   $(ssb-driver-pci-y)
