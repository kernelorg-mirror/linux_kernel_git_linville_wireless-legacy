#ifndef LINUX__SONICS_SILICON_BACKPLANE_H_
#define LINUX__SONICS_SILICON_BACKPLANE_H_

/* Sonics SiliconBackplane support routines. */

#include <linux/types.h>
#include <linux/list.h>
#include <linux/mutex.h>

/* SSB PCI config space registers. */
#define	SSB_BAR0_WIN		0x80	/* Backplane address space 0 */
#define	SSB_BAR1_WIN		0x84	/* Backplane address space 1 */
#define	SSB_SPROMCTL		0x88	/* SPROM control */
#define  SSB_SPROMCTL_WE	0x10	/* SPROM write enable */
#define	SSB_BAR1_CONTROL	0x8c	/* Address space 1 burst control */
#define SSB_PCI_IRQS		0x90	/* PCI interrupts */
#define SSB_PCI_IRQMASK		0x94	/* PCI IRQ control and mask (pcirev >= 6 only) */
#define SSB_BACKPLANE_IRQS	0x98	/* Backplane Interrupts */
#define SSB_GPIO_IN		0xB0	/* GPIO Input (pcirev >= 3 only) */
#define SSB_GPIO_OUT		0xB4	/* GPIO Output (pcirev >= 3 only) */
#define SSB_GPIO_OUT_ENABLE	0xB8	/* GPIO Output Enable/Disable (pcirev >= 3 only) */

#define SSB_BAR0_MAX_RETRIES	50

/* Silicon backplane register definitions */
#define SSB_IPSFLAG		0x0F08
#define SSB_TPSFLAG		0x0F18
#define  SSB_TPSFLAG_BPFLAG	0x0000003F /* Backplane flag # */
#define  SSB_TPSFLAG_ALWAYSIRQ	0x00000040 /* IRQ is always sent on the Backplane */
#define SSB_TMERRLOGA		0x0F48
#define SSB_TMERRLOG		0x0F50
#define SSB_ADMATCH3		0x0F60
#define SSB_ADMATCH2		0x0F68
#define SSB_ADMATCH1		0x0F70
#define SSB_IMSTATE		0x0F90     /* SB Initiator Agent State */
#define  SSB_IMSTATE_PC		0x0000000f /* Pipe Count */
#define  SSB_IMSTATE_AP_MASK	0x00000030 /* Arbitration Priority */
#define  SSB_IMSTATE_AP_BOTH	0x00000000 /* Use both timeslices and token */
#define  SSB_IMSTATE_AP_TS	0x00000010 /* Use timeslices only */
#define  SSB_IMSTATE_AP_TK	0x00000020 /* Use token only */
#define  SSB_IMSTATE_AP_RSV	0x00000030 /* Reserved */
#define  SSB_IMSTATE_IBE	0x00020000 /* In Band Error */
#define  SSB_IMSTATE_TO		0x00040000 /* Timeout */
#define SSB_INTVEC		0x0F94     /* SB Interrupt Mask */
#define  SSB_INTVEC_PCI		0x00000001 /* Enable interrupts for PCI */
#define  SSB_INTVEC_ENET0	0x00000002 /* Enable interrupts for enet 0 */
#define  SSB_INTVEC_ILINE20	0x00000004 /* Enable interrupts for iline20 */
#define  SSB_INTVEC_CODEC	0x00000008 /* Enable interrupts for v90 codec */
#define  SSB_INTVEC_USB		0x00000010 /* Enable interrupts for usb */
#define  SSB_INTVEC_EXTIF	0x00000020 /* Enable interrupts for external i/f */
#define  SSB_INTVEC_ENET1	0x00000040 /* Enable interrupts for enet 1 */
#define SSB_TMSLOW		0x0F98     /* SB Target State Low */
#define  SSB_TMSLOW_RESET	0x00000001 /* Reset */
#define  SSB_TMSLOW_REJECT	0x00000002 /* Reject */
#define  SSB_TMSLOW_CLOCK	0x00010000 /* Clock Enable */
#define  SSB_TMSLOW_FGC		0x00020000 /* Force Gated Clocks On */
#define  SSB_TMSLOW_PE		0x40000000 /* Power Management Enable */
#define  SSB_TMSLOW_BE		0x80000000 /* BIST Enable */
#define SSB_TMSHIGH		0x0F9C     /* SB Target State High */
#define  SSB_TMSHIGH_SERR	0x00000001 /* S-error */
#define  SSB_TMSHIGH_INT	0x00000002 /* Interrupt */
#define  SSB_TMSHIGH_BUSY	0x00000004 /* Busy */
#define  SSB_TMSHIGH_TO		0x00000020 /* Timeout. Backplane rev >= 2.3 only */
#define  SSB_TMSHIGH_COREFL	0x1FFF0000 /* Core specific flags */
#define  SSB_TMSHIGH_COREFL_SHIFT	16
#define  SSB_TMSHIGH_DMA64	0x10000000 /* 64bit DMA supported */
#define  SSB_TMSHIGH_GCR	0x20000000 /* Gated Clock Request */
#define  SSB_TMSHIGH_BISTF	0x40000000 /* BIST Failed */
#define  SSB_TMSHIGH_BISTD	0x80000000 /* BIST Done */
#define SSB_BWA0		0x0FA0
#define SSB_IMCFGLO		0x0FA8
#define  SSB_IMCFGLO_SERTO	0x00000007 /* Service timeout */
#define  SSB_IMCFGLO_REQTO	0x00000070 /* Request timeout */
#define  SSB_IMCFGLO_REQTO_SHIFT	4
#define  SSB_IMCFGLO_CONNID	0x00FF0000 /* Connection ID */
#define  SSB_IMCFGLO_CONNID_SHIFT	16
#define SSB_IMCFGHI		0x0FAC
#define SSB_BCONFIG		0x0FC0
#define SSB_BSTATE		0x0FC8
#define SSB_ACTCFG		0x0FD8
#define SSB_FLAGST		0x0FE8
#define SSB_IDLOW		0x0FF8
#define  SSB_IDLOW_CFGSP	0x00000003 /* Config Space */
#define  SSB_IDLOW_ADDRNGE	0x00000038 /* Address Ranges supported */
#define  SSB_IDLOW_ADDRNGE_SHIFT	3
#define  SSB_IDLOW_SYNC		0x00000040
#define  SSB_IDLOW_INITIATOR	0x00000080
#define  SSB_IDLOW_MIBL		0x00000F00 /* Minimum Backplane latency */
#define  SSB_IDLOW_MIBL_SHIFT	8
#define  SSB_IDLOW_MABL		0x0000F000 /* Maximum Backplane latency */
#define  SSB_IDLOW_MABL_SHIFT	12
#define  SSB_IDLOW_TIF		0x00010000 /* This Initiator is first */
#define  SSB_IDLOW_CCW		0x000C0000 /* Cycle counter width */
#define  SSB_IDLOW_CCW_SHIFT	18
#define  SSB_IDLOW_TPT		0x00F00000 /* Target ports */
#define  SSB_IDLOW_TPT_SHIFT	20
#define  SSB_IDLOW_INITP	0x0F000000 /* Initiator ports */
#define  SSB_IDLOW_INITP_SHIFT	24
#define  SSB_IDLOW_SSBREV	0xF0000000 /* Sonics Backplane Revision code */
#define  SSB_IDLOW_SSBREV_22	0x00000000 /* <= 2.2 */
#define  SSB_IDLOW_SSBREV_23	0x10000000 /* 2.3 */
#define SSB_IDHIGH		0x0FFC     /* SB Identification High */
#define  SSB_IDHIGH_RCLO	0x0000000F /* Revision Code (low part) */
#define  SSB_IDHIGH_CC		0x00008FF0 /* Core Code */
#define  SSB_IDHIGH_CC_SHIFT	4
#define  SSB_IDHIGH_RCHI	0x00007000 /* Revision Code (high part) */
#define  SSB_IDHIGH_RCHI_SHIFT	8	   /* yes, shift 8 is right */
#define  SSB_IDHIGH_VC		0xFFFF0000 /* Vendor Code */
#define  SSB_IDHIGH_VC_SHIFT	16

/* SPROM shadow area. If not otherwise noted, fields are
 * two bytes wide. Note that the SPROM can _only_ be read
 * in two-byte quantinies.
 */
#define SSB_SPROMSIZE_WORDS		64
#define SSB_SPROMSIZE_BYTES		(SSB_SPROMSIZE_WORDS * sizeof(u16))
#define SSB_SPROM_BASE			0x1000
#define SSB_SPROM_REVISION		0x107E
#define  SSB_SPROM_REVISION_REV		0x00FF	/* SPROM Revision number */
#define  SSB_SPROM_REVISION_CRC		0xFF00	/* SPROM CRC8 value */
#define  SSB_SPROM_REVISION_CRC_SHIFT	8
/* SPROM Revision 1 */
#define SSB_SPROM1_SPID			0x1004	/* Subsystem Product ID for PCI */
#define SSB_SPROM1_SVID			0x1006	/* Subsystem Vendor ID for PCI */
#define SSB_SPROM1_PID			0x1008	/* Product ID for PCI */
#define SSB_SPROM1_IL0MAC		0x1048	/* 6 bytes MAC address for 802.11b/g */
#define SSB_SPROM1_ET0MAC		0x104E	/* 6 bytes MAC address for Ethernet */
#define SSB_SPROM1_ET1MAC		0x1054	/* 6 bytes MAC address for 802.11a */
#define SSB_SPROM1_ETHPHY		0x105A	/* Ethernet PHY settings */
#define  SSB_SPROM1_ETHPHY_ET0A		0x001F	/* MII Address for enet0 */
#define  SSB_SPROM1_ETHPHY_ET1A		0x03E0	/* MII Address for enet1 */
#define  SSB_SPROM1_ETHPHY_ET1A_SHIFT	5
#define  SSB_SPROM1_ETHPHY_ET0M		(1<<14)	/* MDIO for enet0 */
#define  SSB_SPROM1_ETHPHY_ET1M		(1<<15)	/* MDIO for enet1 */
#define SSB_SPROM1_BINF			0x105C	/* Board info */
#define  SSB_SPROM1_BINF_BREV		0x00FF	/* Board Revision */
#define  SSB_SPROM1_BINF_CCODE		0x0F00	/* Country Code */
#define  SSB_SPROM1_BINF_CCODE_SHIFT	8
#define  SSB_SPROM1_BINF_ANTA		0x3000	/* Available A-PHY antennas */
#define  SSB_SPROM1_BINF_ANTA_SHIFT	12
#define  SSB_SPROM1_BINF_ANTBG		0xC000	/* Available B-PHY antennas */
#define  SSB_SPROM1_BINF_ANTBG_SHIFT	14
#define SSB_SPROM1_PA0B0		0x105E
#define SSB_SPROM1_PA0B1		0x1060
#define SSB_SPROM1_PA0B2		0x1062
#define SSB_SPROM1_GPIOA		0x1064	/* General Purpose IO pins 0 and 1 */
#define  SSB_SPROM1_GPIOA_P0		0x00FF	/* Pin 0 */
#define  SSB_SPROM1_GPIOA_P1		0xFF00	/* Pin 1 */
#define  SSB_SPROM1_GPIOA_P1_SHIFT	8
#define SSB_SPROM1_GPIOB		0x1066	/* General Purpuse IO pins 2 and 3 */
#define  SSB_SPROM1_GPIOB_P2		0x00FF	/* Pin 2 */
#define  SSB_SPROM1_GPIOB_P3		0xFF00	/* Pin 3 */
#define  SSB_SPROM1_GPIOB_P3_SHIFT	8
#define SSB_SPROM1_MAXPWR		0x1068	/* Power Amplifier Max Power */
#define  SSB_SPROM1_MAXPWR_A		0x00FF	/* A-PHY (in dBm Q5.2) */
#define  SSB_SPROM1_MAXPWR_BG		0xFF00	/* B-PHY and G-PHY (in dBm Q5.2) */
#define  SSB_SPROM1_MAXPWR_BG_SHIFT	8
#define SSB_SPROM1_PA1B0		0x106A
#define SSB_SPROM1_PA1B1		0x106C
#define SSB_SPROM1_PA1B2		0x106E
#define SSB_SPROM1_ITSSI		0x1070	/* Idle TSSI Target */
#define  SSB_SPROM1_ITSSI_A		0x00FF	/* A-PHY */
#define  SSB_SPROM1_ITSSI_BG		0xFF00	/* B-PHY and G-PHY */
#define  SSB_SPROM1_ITSSI_BG_SHIFT	8
#define SSB_SPROM1_BFLLO		0x1072	/* Boardflags (low 16 bits) */
#define SSB_SPROM1_AGAIN		0x1074	/* Antenna Gain (in dBm Q5.2) */
#define  SSB_SPROM1_AGAIN_A		0x00FF	/* A-PHY */
#define  SSB_SPROM1_AGAIN_BG		0xFF00	/* B-PHY and G-PHY */
#define  SSB_SPROM1_AGAIN_BG_SHIFT	8
#define SSB_SPROM1_OEM			0x1076	/* 8 bytes OEM string (rev 1 only) */
/* SPROM Revision 2 (inherits from rev 1) */
#define SSB_SPROM2_BFLHI		0x1038	/* Boardflags (high 16 bits) */
#define SSB_SPROM2_MAXP_A		0x103A	/* A-PHY Max Power */
#define  SSB_SPROM2_MAXP_A_HI		0x00FF	/* Max Power High */
#define  SSB_SPROM2_MAXP_A_LO		0xFF00	/* Max Power Low */
#define  SSB_SPROM2_MAXP_A_LO_SHIFT	8
#define SSB_SPROM2_PA1LOB0		0x103C	/* A-PHY PowerAmplifier Low Settings */
#define SSB_SPROM2_PA1LOB1		0x103E	/* A-PHY PowerAmplifier Low Settings */
#define SSB_SPROM2_PA1LOB2		0x1040	/* A-PHY PowerAmplifier Low Settings */
#define SSB_SPROM2_PA1HIB0		0x1042	/* A-PHY PowerAmplifier High Settings */
#define SSB_SPROM2_PA1HIB1		0x1044	/* A-PHY PowerAmplifier High Settings */
#define SSB_SPROM2_PA1HIB2		0x1046	/* A-PHY PowerAmplifier High Settings */
#define SSB_SPROM2_OPO			0x1078	/* OFDM Power Offset from CCK Level */
#define  SSB_SPROM2_OPO_VALUE		0x00FF
#define  SSB_SPROM2_OPO_UNUSED		0xFF00
#define SSB_SPROM2_CCODE		0x107C	/* Two char Country Code */
/* SPROM Revision 3 (inherits from rev 2) */
#define SSB_SPROM3_OFDMAPO		0x102C	/* A-PHY OFDM Mid Power Offset (4 bytes, BigEndian) */
#define SSB_SPROM3_OFDMALPO		0x1030	/* A-PHY OFDM Low Power Offset (4 bytes, BigEndian) */
#define SSB_SPROM3_OFDMAHPO		0x1034	/* A-PHY OFDM High Power Offset (4 bytes, BigEndian) */
#define SSB_SPROM3_GPIOLDC		0x1042	/* GPIO LED Powersave Duty Cycle (4 bytes, BigEndian) */
#define  SSB_SPROM3_GPIOLDC_OFF		0x0000FF00	/* Off Count */
#define  SSB_SPROM3_GPIOLDC_OFF_SHIFT	8
#define  SSB_SPROM3_GPIOLDC_ON		0x00FF0000	/* On Count */
#define  SSB_SPROM3_GPIOLDC_ON_SHIFT	16
#define SSB_SPROM3_CCKPO		0x1078	/* CCK Power Offset */
#define  SSB_SPROM3_CCKPO_1M		0x000F	/* 1M Rate PO */
#define  SSB_SPROM3_CCKPO_2M		0x00F0	/* 2M Rate PO */
#define  SSB_SPROM3_CCKPO_2M_SHIFT	4
#define  SSB_SPROM3_CCKPO_55M		0x0F00	/* 5.5M Rate PO */
#define  SSB_SPROM3_CCKPO_55M_SHIFT	8
#define  SSB_SPROM3_CCKPO_11M		0xF000	/* 11M Rate PO */
#define  SSB_SPROM3_CCKPO_11M_SHIFT	12
#define  SSB_SPROM3_OFDMGPO		0x107A	/* G-PHY OFDM Power Offset (4 bytes, BigEndian) */

/* Values for SSB_SPROM1_BINF_CCODE */
enum {
	SSB_SPROM1CCODE_WORLD = 0,
	SSB_SPROM1CCODE_THAILAND,
	SSB_SPROM1CCODE_ISRAEL,
	SSB_SPROM1CCODE_JORDAN,
	SSB_SPROM1CCODE_CHINA,
	SSB_SPROM1CCODE_JAPAN,
	SSB_SPROM1CCODE_USA_CANADA_ANZ,
	SSB_SPROM1CCODE_EUROPE,
	SSB_SPROM1CCODE_USA_LOW,
	SSB_SPROM1CCODE_JAPAN_HIGH,
	SSB_SPROM1CCODE_ALL,
	SSB_SPROM1CCODE_NONE,
};


/* Core Code values. */
#define SSB_CC_CHIPCOMMON	0x800
#define SSB_CC_ILINE20		0x801
#define SSB_CC_SDRAM		0x803
#define SSB_CC_PCI		0x804
#define SSB_CC_MIPS		0x805
#define SSB_CC_ETHERNET		0x806
#define SSB_CC_V90		0x807
#define SSB_CC_USB11_HOSTDEV	0x808
#define SSB_CC_ADSL		0x809
#define SSB_CC_ILINE100		0x80A
#define SSB_CC_IPSEC		0x80B
#define SSB_CC_PCMCIA		0x80D
#define SSB_CC_INTERNAL_MEM	0x80E
#define SSB_CC_MEMC_SDRAM	0x80F
#define SSB_CC_EXTIF		0x811
#define SSB_CC_80211		0x812
#define SSB_CC_MIPS_3302	0x816
#define SSB_CC_USB11_HOST	0x817
#define SSB_CC_USB11_DEV	0x818
#define SSB_CC_USB20_HOST	0x819
#define SSB_CC_USB20_DEV	0x81A
#define SSB_CC_SDIO_HOST	0x81B
#define SSB_CC_ROBOSWITCH	0x81C
#define SSB_CC_PARA_ATA		0x81D
#define SSB_CC_SATA_XORDMA	0x81E
#define SSB_CC_ETHERNET_GBIT	0x81F
#define SSB_CC_PCIE		0x820
#define SSB_CC_MIMO_PHY		0x821
#define SSB_CC_SRAM_CTRLR	0x822
#define SSB_CC_MINI_MACPHY	0x823
#define SSB_CC_ARM_1176		0x824
#define SSB_CC_ARM_7TDMI	0x825


/* ChipCommon core registers. */
#define SSB_CHIPCOMMON_CHIPID		0x0000
#define  SSB_CHIPCOMMON_IDMASK		0x0000FFFF
#define  SSB_CHIPCOMMON_REVMASK		0x000F0000
#define  SSB_CHIPCOMMON_REVSHIFT	16
#define  SSB_CHIPCOMMON_PACKMASK	0x00F00000
#define  SSB_CHIPCOMMON_PACKSHIFT	20
#define  SSB_CHIPCOMMON_NRCORESMASK	0x0F000000
#define  SSB_CHIPCOMMON_NRCORESSHIFT	24
#define SSB_CHIPCOMMON_CAP	 	0x0004		/* Capabilities */
#define  SSB_CHIPCOMMON_CAP_NRUART	0x00000003	/* # of UARTs */
#define  SSB_CHIPCOMMON_CAP_MIPSEB	0x00000004	/* MIPS in BigEndian Mode */
#define  SSB_CHIPCOMMON_CAP_UARTCLK	0x00000018	/* UART clock select */
#define  SSB_CHIPCOMMON_CAP_UARTGPIO	0x00000020	/* UARTs on GPIO 15-12 */
#define  SSB_CHIPCOMMON_CAP_EXTBUS	0x000000C0	/* External buses present */
#define  SSB_CHIPCOMMON_CAP_FLASHT	0x00000700	/* Flash Type */
#define  SSB_CHIPCOMMON_CAP_PLLT	0x00038000	/* PLL Type */
#define  SSB_CHIPCOMMON_CAP_PCTL	0x00040000	/* Power Control */
#define  SSB_CHIPCOMMON_CAP_OTPS	0x00380000	/* OTP size */
#define  SSB_CHIPCOMMON_CAP_JTAGM	0x00400000	/* JTAG master present */
#define  SSB_CHIPCOMMON_CAP_BROM	0x00800000	/* Internal boot ROM active */
#define  SSB_CHIPCOMMON_CAP_64BIT	0x08000000	/* 64-bit Backplane */
#define SSB_CHIPCOMMON_CORECTL		0x0008
#define SSB_CHIPCOMMON_BIST		0x000C
#define SSB_CHIPCOMMON_OTPSTAT		0x0010
#define SSB_CHIPCOMMON_OTPCTL		0x0014
#define SSB_CHIPCOMMON_OTPPRG		0x0018
#define SSB_CHIPCOMMON_IRQSTAT		0x0020
#define SSB_CHIPCOMMON_IRQMASK		0x0024
#define SSB_CHIPCOMMON_CHIPCTL		0x0028	/* Rev >= 11 only */
#define SSB_CHIPCOMMON_CHIPSTAT		0x002C	/* Rev >= 11 only */
#define SSB_CHIPCOMMON_JTAGCMD		0x0030	/* Rev >= 10 only */
#define SSB_CHIPCOMMON_JTAGIR		0x0034	/* Rev >= 10 only */
#define SSB_CHIPCOMMON_JTAGDR		0x0038	/* Rev >= 10 only */
#define SSB_CHIPCOMMON_JTAGCTL		0x003C	/* Rev >= 10 only */
#define SSB_CHIPCOMMON_FLASHCTL		0x0040
#define SSB_CHIPCOMMON_FLASHADDR	0x0044
#define SSB_CHIPCOMMON_FLASHDATA	0x0048
#define SSB_CHIPCOMMON_BCAST_ADDR	0x0050
#define SSB_CHIPCOMMON_BCAST_DATA	0x0054
#define SSB_CHIPCOMMON_GPIOIN		0x0060
#define SSB_CHIPCOMMON_GPIOOUT		0x0064
#define SSB_CHIPCOMMON_GPIOOUTEN	0x0068
#define SSB_CHIPCOMMON_GPIOCTL		0x006C
#define SSB_CHIPCOMMON_GPIOPOL		0x0070
#define SSB_CHIPCOMMON_GPIOIRQ		0x0074
#define SSB_CHIPCOMMON_WATCHDOG		0x0080
#define SSB_CHIPCOMMON_CLOCK_N		0x0090
#define SSB_CHIPCOMMON_CLOCK_SB		0x0094
#define SSB_CHIPCOMMON_CLOCK_PCI	0x0098
#define SSB_CHIPCOMMON_CLOCK_M2		0x009C
#define SSB_CHIPCOMMON_CLOCK_MIPS	0x00A0
#define SSB_CHIPCOMMON_UARTCLKDIV	0x00A4	/* Rev >= 3 only */
#define SSB_CHIPCOMMON_PLLONDELAY	0x00B0	/* Rev >= 4 only */
#define SSB_CHIPCOMMON_FREFSELDELAY	0x00B4	/* Rev >= 4 only */
#define SSB_CHIPCOMMON_SLOWCLKCTL	0x00B8	/* 6 <= Rev <= 9 only */
#define SSB_CHIPCOMMON_SYSCLKCTL	0x00C0	/* Rev >= 3 only */
#define SSB_CHIPCOMMON_CLKSTSTR		0x00C4	/* Rev >= 3 only */

/* PCI core registers. */
#define SSB_PCICORE_CTL		0x0000	/* PCI Control */
#define SSB_PCICORE_ARBCTL	0x0010	/* PCI Arbiter Control */
#define SSB_PCICORE_ISTAT	0x0020	/* Interrupt status */
#define SSB_PCICORE_IMASK	0x0024	/* Interrupt mask */
#define SSB_PCICORE_MBOX	0x0028	/* Backplane to PCI Mailbox */
#define SSB_PCICORE_BCAST_ADDR	0x0050	/* Backplane Broadcast Address */
#define SSB_PCICORE_BCAST_DATA	0x0054	/* Backplane Broadcast Data */
#define SSB_PCICORE_GPIO_IN	0x0060	/* rev >= 2 only */
#define SSB_PCICORE_GPIO_OUT	0x0064	/* rev >= 2 only */
#define SSB_PCICORE_GPIO_ENABLE	0x0068	/* rev >= 2 only */
#define SSB_PCICORE_GPIO_CTL	0x006C	/* rev >= 2 only */
#define SSB_PCICORE_TRANS0	0x0100	/* Backplane to PCI translation 0 (sbtopci0) */
#define SSB_PCICORE_TRANS1	0x0104	/* Backplane to PCI translation 1 (sbtopci1) */
#define SSB_PCICORE_TRANS2	0x0108	/* Backplane to PCI translation 2 (dbtopci2) */
#define  SSB_PCICORE_TRANS2_MEM		0x00000000
#define  SSB_PCICORE_TRANS2_IO		0x00000001
#define  SSB_PCICORE_TRANS2_CFG0	0x00000002
#define  SSB_PCICORE_TRANS2_CFG1	0x00000003
#define  SSB_PCICORE_TRANS2_PREF	0x00000004	/* Prefetch enable */
#define  SSB_PCICORE_TRANS2_BURST	0x00000008	/* Burst enable */
#define  SSB_PCICORE_TRANS2_MRM		0x00000020	/* Memory Read Multiple */
#define  SSB_PCICORE_TRANS2_MASK0	0xfc000000
#define  SSB_PCICORE_TRANS2_MASK1	0xfc000000
#define  SSB_PCICORE_TRANS2_MASK2	0xc0000000



struct pci_dev;


struct ssb_sprom_r1 {
	u16 pci_spid;		/* Subsystem Product ID for PCI */
	u16 pci_svid;		/* Subsystem Vendor ID for PCI */
	u16 pci_pid;		/* Product ID for PCI */
	u8 il0mac[6];		/* MAC address for 802.11b/g */
	u8 et0mac[6];		/* MAC address for Ethernet */
	u8 et1mac[6];		/* MAC address for 802.11a */
	u8 et0phyaddr:5;	/* MII address for enet0 */
	u8 et1phyaddr:5;	/* MII address for enet1 */
	u8 et0mdcport:1;	/* MDIO for enet0 */
	u8 et1mdcport:1;	/* MDIO for enet1 */
	u8 board_rev;		/* Board revision */
	u8 country_code:4;	/* Country Code */
	u8 antenna_a:2;		/* Antenna 0/1 available for A-PHY */
	u8 antenna_bg:2;	/* Antenna 0/1 available for B-PHY and G-PHY */
	u16 pa0b0;
	u16 pa0b1;
	u16 pa0b2;
	u16 pa1b0;
	u16 pa1b1;
	u16 pa1b2;
	u8 gpio0;		/* GPIO pin 0 */
	u8 gpio1;		/* GPIO pin 1 */
	u8 gpio2;		/* GPIO pin 2 */
	u8 gpio3;		/* GPIO pin 3 */
	u16 maxpwr_a;		/* A-PHY Power Amplifier Max Power (in dBm Q5.2) */
	u16 maxpwr_bg;		/* B/G-PHY Power Amplifier Max Power (in dBm Q5.2) */
	u8 itssi_a;		/* Idle TSSI Target for A-PHY */
	u8 itssi_bg;		/* Idle TSSI Target for B/G-PHY */
	u16 boardflags_lo;	/* Boardflags (low 16 bits) */
	u8 antenna_gain_a;	/* A-PHY Antenna gain (in dBm Q5.2) */
	u8 antenna_gain_bg;	/* B/G-PHY Antenna gain (in dBm Q5.2) */
	u8 oem[8];		/* OEM string (rev 1 only) */
};

struct ssb_sprom_r2 {
	u16 boardflags_hi;	/* Boardflags (high 16 bits) */
	u8 maxpwr_a_lo;		/* A-PHY Max Power Low */
	u8 maxpwr_a_hi;		/* A-PHY Max Power High */
	u16 pa1lob0;		/* A-PHY PA Low Settings */
	u16 pa1lob1;		/* A-PHY PA Low Settings */
	u16 pa1lob2;		/* A-PHY PA Low Settings */
	u16 pa1hib0;		/* A-PHY PA High Settings */
	u16 pa1hib1;		/* A-PHY PA High Settings */
	u16 pa1hib2;		/* A-PHY PA High Settings */
	u8 ofdm_pwr_off;	/* OFDM Power Offset from CCK Level */
	u8 country_str[2];	/* Two char Country Code */
};

struct ssb_sprom_r3 {
	u32 ofdmapo;		/* A-PHY OFDM Mid Power Offset */
	u32 ofdmalpo;		/* A-PHY OFDM Low Power Offset */
	u32 ofdmahpo;		/* A-PHY OFDM High Power Offset */
	u8 gpioldc_on_cnt;	/* GPIO LED Powersave Duty Cycle ON count */
	u8 gpioldc_off_cnt;	/* GPIO LED Powersave Duty Cycle OFF count */
	u8 cckpo_1M:4;		/* CCK Power Offset for Rate 1M */
	u8 cckpo_2M:4;		/* CCK Power Offset for Rate 2M */
	u8 cckpo_55M:4;		/* CCK Power Offset for Rate 5.5M */
	u8 cckpo_11M:4;		/* CCK Power Offset for Rate 11M */
	u32 ofdmgpo;		/* G-PHY OFDM Power Offset */
};

struct ssb_sprom_r4 {
	/* TODO */
};

struct ssb_sprom {
	u8 revision;
	u8 crc;
	/* The valid r# fields are selected by the "revision".
	 * Revision 3 and lower inherit from lower revisions.
	 */
	union {
		struct {
			struct ssb_sprom_r1 r1;
			struct ssb_sprom_r2 r2;
			struct ssb_sprom_r3 r3;
		};
		struct ssb_sprom_r4 r4;
	};
};

/**
 * struct ssb_core - Sonics Silicon Backplane core
 * @cc:		CoreCode ID. See SSB_CC_???
 * @vendor:	Core vendor ID number.
 * @rev:	Core revision code.
 * @index:	Index in the ssb->cores array.
 * @priv:	Private data for use by the driver.
 * 		This is not touched by the ssb subsystem (except
 * 		initialized to NULL in ssb_probe_cores()).
 */
struct ssb_core {
	u16 cc;
	u16 vendor;
	u8 rev;
	u8 index;

	void *priv;
};

/**
 * struct ssb - Sonics Silicon Backplane
 * @chipcommon_capabilities	ChipCommon capabilities are stored here
 * 				for convenience (if available).
 * @chip_id:			Chip ID.
 * @chip_rev:			Chip Revision.
 * @chip_package:		Chip Package.
 * @nr_cores:			Arraysize of "cores".
 * @cores:			Array of all available cores.
 * @current_core:		Pointer to the currently mapped core. Don't
 * 				modify directly. Use ssb_switch_core().
 *
 * @current_core_offset:	Internal. Use ssb_core_offset().
 */
struct ssb {
	u32 chipcommon_capabilities;
	u16 chip_id;
	u8 chip_rev;
	u8 chip_package;

	u8 nr_cores;
	struct ssb_core	*cores;
	struct ssb_core *current_core;

	/* The following stuff is considered
	 * to be internal to ssb. */

#ifdef CONFIG_BCM947XX
	u32 current_core_offset;
#endif
	struct pci_dev *pci_dev;
	void __iomem *mmio;

	int (*device_suspend)(struct ssb *ssb);
	int (*device_resume)(struct ssb *ssb);
	struct mutex suspend_mutex;

	struct mutex mutex;
	struct list_head list;
};

/**
 * ssb_core_offset - Get the MMIO core-specific offset.
 * Add this offset to all MMIO offsets on every MMIO
 * access to the core.
 * @ssb:	Pointer to struct ssb.
 */
static inline u32 ssb_core_offset(struct ssb *ssb)
{
#ifdef CONFIG_BCM947XX
	return ssb->current_core_offset;
#else
	return 0;
#endif
}

/**
 * ssb_init - Initialize struct ssb.
 * Call this before initializing the hardware.
 * @ssb:	Pointer to struct ssb to init. This will usually
 * 		be embedded in the device's private struct.
 * @pci_dev:	Pointer to the PCI device.
 * @mmio:	Pointer to the MMIO area of the device.
 * @device_suspend:	This callback suspends any device activity (IRQ...)
 * @device_resume:	This callback resumes the device activity again.
 */
int ssb_init(struct ssb *ssb,
	     struct pci_dev *pci_dev,
	     void __iomem *mmio,
	     int (*device_suspend)(struct ssb *ssb),
	     int (*device_resume)(struct ssb *ssb));
/** ssb_exit - Clean up and destroy ssb. */
void ssb_exit(struct ssb *ssb);

/**
 * ssb_start - Start the ssb operation.
 * Call this after initializing the hardware.
 * @ssb:	Pointer to struct ssb.
 */
int ssb_start(struct ssb *ssb);
/**
 * ssb_stop - Stop the ssb operation.
 * Call this before shutting down the hardware.
 * @ssb:	Pointer to struct ssb.
 */
void ssb_stop(struct ssb *ssb);

/**
 * struct ssb_nrcores_elem - Array element of the
 * "number of cores" fallback array.
 * This array is browsed, if there is no ChipCommon rev >= 4
 * core available.
 * @chip_id_key:	The CHIPID key value for browsing the array.
 * @nr_cores_value:	The number of available cores on this CHIPID.
 */
struct ssb_nrcores_elem {
	u16 chip_id_key;
	u8 nr_cores_value;
};

/**
 * ssb_probe_cores - Search and probe all available cores.
 * Returns 0 on success or an error code on failure.
 * @ssb:		Pointer to struct ssb.
 * @chipid_fallback:	Fallback CHIPID value. This is only used,
 * 			if there is no ChipCommon to read the
 * 			CHIPID from.
 * @nrcores_fallback:	An array of struct ssb_nrcores_elem to determine
 * 			the number of cores on a given CHIPID, if there
 * 			is no ChipCommon rev >= 4.
 * @nrcores_fb_size:	ARRAY_SIZE(nrcores_fallback)
 */
int ssb_probe_cores(struct ssb *ssb,
		    u16 chipid_fallback,
		    const struct ssb_nrcores_elem *nrcores_fallback,
		    size_t nrcores_fb_size);
/**
 * ssb_switch_core - Switch the "current_core" to another
 * one out of the ssb->cores array.
 * Current core IRQs must be disabled when calling this.
 * Returns 0 on success or an error code on failure.
 * @ssb:	Pointer to struct ssb.
 * @new_core:	The new core to switch to.
 */
int ssb_switch_core(struct ssb *ssb,
		    struct ssb_core *new_core);

/**
 * ssb_core_is_enabled - Check if current_core is enabled in hardware.
 * Returns a boolean.
 * @ssb:	Pointer to struct ssb.
 */
int ssb_core_is_enabled(struct ssb *ssb);
/**
 * ssb_core_enable - Reset and enable current_core.
 * Current core IRQs must be disabled when calling this.
 * @ssb:	Pointer to struct ssb.
 * @core_specific_flags:	Additional SSB_TMSLOW flags for
 * 				this core. Pass 0 for none.
 */
void ssb_core_enable(struct ssb *ssb, u32 core_specific_flags);
/**
 * ssb_core_disable - Disable current_core.
 * Current core IRQs must be disabled when calling this.
 * @ssb:	Pointer to struct ssb.
 * @core_specific_flags:	Additional SSB_TMSLOW flags for
 * 				this core. Pass 0 for none.
 */
void ssb_core_disable(struct ssb *ssb, u32 core_specific_flags);
/**
 * ssb_cores_connect - Connect I/O cores to the backplane.
 * Cores need to be connected to the backplane in order
 * to route interrupts, for example.
 * Current core IRQs must be disabled when calling this.
 * Returns 0 on success or an error code on failure.
 * @ssb:	Pointer to struct ssb.
 * @coremask:	Bitmask of cores to connect.
 */
int ssb_cores_connect(struct ssb *ssb, u32 coremask);

/**
 * ssb_sprom_read - Read the SPROM from the chip,
 * interpret the information and put it into "sprom".
 * This function checks the CRC after reading.
 * Returns 0 on success or an error code on failure.
 * @ssb:	Pointer to struct ssb.
 * @sprom:	Pointer to the buffer.
 * @force:	If true, don't error out on a bad CRC.
 */
int ssb_sprom_read(struct ssb *ssb, struct ssb_sprom *sprom, int force);

#endif /* LINUX__SONICS_SILICON_BACKPLANE_H_ */
