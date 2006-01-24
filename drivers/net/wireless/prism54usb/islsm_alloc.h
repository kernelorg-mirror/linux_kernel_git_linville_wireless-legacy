/*
  Small block allocator.
*/

#ifndef _HAS_ISLSM_ALLOC_H
#define _HAS_ISLSM_ALLOC_H

#include <linux/skbuff.h>
#include <linux/list.h>
#include <linux/types.h>

#define ISLSM_BLOCK_SIZE (1<<8)
/* oversized for some,
   but should be okay for all */
#define ISLSM_80211_FW_HEADROOM 0x70

enum block_status {
	FREE = 0,
	ALLOCED,
};

// description of one block of memory
typedef struct mem_block {

	/* the length of the block must be maintained at boundaries,
	 * for the first and last block of the contiguous blocks
	 * length starts from zero; it can be seen as the offset between
	 * the first and the last block of the region */

	unsigned                length;

	/* status of the block, only useful for the first block of a
	 * contiguous region */
	enum block_status       status;

	/* ISL status of the block -- need to understand what's
	   in there */
	//struct sk_buff          skb;

	/* The block is either located in a
	   chain of free and occupied blocks,
	   or is part of a block */
	struct list_head        chain;

} mem_block_t;

typedef struct mem_descr {
	uint32_t                start_addr;
	uint32_t                end_addr;

	/* The memory layout of the device is represented as an array of
	 * mem_block_t
	 */
	mem_block_t            *memarray;
	unsigned                memarray_size;

	spinlock_t              slock;

	struct list_head        free;
	//struct list_head        alloced;
} mem_descr_t;

void                    islsm_alloc_test(mem_descr_t *mem);
int                     islsm_alloc_create(mem_descr_t *, uint32_t start,
					   uint32_t end);
void                    islsm_alloc_destroy(mem_descr_t *);

/* functions exported to other modules */
uint32_t                islsm_alloc(mem_descr_t *, size_t size);
void                    islsm_free(mem_descr_t *, uint32_t addr);

#endif				/* _HAS_ISLSM_ALLOC_H */
