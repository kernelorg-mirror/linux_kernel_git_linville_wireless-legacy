#ifndef AVS_CAPHDR_H
#define AVS_CAPHDR_H

struct avs_caphdr {
	__be32 version;
	__be32 length;
	__be64 mactime;
	__be64 hosttime;
	__be32 phytype;
	__be32 channel;
	__be32 datarate;
	__be32 antenna;
	__be32 priority;
	__be32 ssi_type;
	__be32 ssi_signal;	/* signed */
	__be32 ssi_noise;	/* signed */
	__be32 preamble;
	__be32 encoding;
} __attribute__ ((packed));

#endif /* AVS_CAPHDR_H */
