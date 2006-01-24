#include <linux/spinlock.h>
#include <linux/slab.h>
/* for EXPORT_SYMBOL */
#include <linux/module.h>

#include "islsm_alloc.h"
#include "islsm_log.h"

static mem_block_t *
alloc_first_fit(struct list_head *list, unsigned block_size)
{
	struct list_head *p;
	mem_block_t *current_block;
	/* run through the list */
	list_for_each(p, list) {
		current_block = list_entry(p, mem_block_t, chain);
		if (current_block->length >= (block_size - 1)) {
			islog(L_ALLOC, "found block of size %i\n",
			      current_block->length);
			return current_block;
		}
	}
	return 0;
}

/* get the block number for a fiven address */
static inline int
array_index(mem_descr_t *mem, uint32_t addr)
{
	uint32_t offset = addr - mem->start_addr;
	return offset / ISLSM_BLOCK_SIZE;
}

static void
block_status_change(mem_block_t *block,
		    unsigned block_len, enum block_status status)
{
	mem_block_t *end_block;
	block->length = block_len;
	block->status = status;
	end_block = block + block_len;
	end_block->status = status;
	end_block->length = block_len;
}

/* coalesce adjascent free memory blocks if
   possible. Input : two adjascent blocks. */
static int
islsm_coalesce(mem_block_t *first, mem_block_t *second)
{
	FN_ENTER;

	if (first->status != FREE || second->status != FREE) {
		FN_EXIT1(0);
		return 0;
	}

	/* both blocks are free, they need to be coalesced */
	block_status_change(first, first->length + second->length + 1, FREE);
	/* remove the second block from the chain */
	list_del_init(&second->chain);

	FN_EXIT1(1);
	return 1;
}

/* block_size here is the *real* block size */
static inline void
split_free_block(mem_block_t *block, unsigned block_size)
{
	unsigned old_length = block->length;
	/* This function would be less complicated if we only
	   maintained a list of blocks without the array */

	/* new occupied block maintenance */
	block_status_change(block, block_size - 1, ALLOCED);

	/* insert the remainder block in the free list,
	   if there's something remaining */
	if ((old_length + 1) > block_size) {
		/* length should be positive or zero */
		unsigned length = old_length - block_size;
		mem_block_t *smaller_free_block = block + block_size;

		block_status_change(smaller_free_block, length, FREE);
		list_add(&smaller_free_block->chain, &block->chain);
	}

	/* remove the allocated block from the free block list */
	list_del_init(&block->chain);
	return;
}

/* given the last block of a free block region, gives you the index of
 * the head of the free block region */
static inline mem_block_t *
block_start(mem_block_t *block)
{
	unsigned offset = block->length;
	return block - offset;
}

/* remove a block from the list of the allocated blocks */
/* static void */
/* remove_alloced_block(mem_block_t *block) */
/* { */
/* 	list_del_init(&block->chain); */
/* } */

/* insert block in list in address order for the list of free blocks */
static void
insert_free_block_addr_ordered(struct list_head *list, mem_block_t *block)
{
	int done = 0;
	struct list_head *p;

	mem_block_t *current_block;
	/* run through the list */
	list_for_each(p, list) {
		current_block = list_entry(p, mem_block_t, chain);
		if (current_block > block) {
			/* insert ourselves *before* the current block */
			list_add_tail(&block->chain, &current_block->chain);
			done = 1;
			break;
		}
	}

	/* we're at the end of the memory */
	if (!done)
		list_add_tail(&block->chain, list);

	return;
}

void
islsm_free(mem_descr_t *mem, uint32_t addr)
{
	int index, coal = 0;
	mem_block_t *block;
	unsigned long flags;

	FN_ENTER;

	if (!mem->start_addr && !mem->end_addr) {
		printk(KERN_ERR "%s: unallocation requested with uninitialized allocator\n",
		       "islsm");
		goto out;
	}

	islog(L_FUNC, "free address %x\n", addr);

	BUG_ON(addr < mem->start_addr);
	BUG_ON(addr >= mem->end_addr);
	index = array_index(mem, addr);
	BUG_ON(index >= mem->memarray_size);
	block = &mem->memarray[index];

	/* change state of the block, remove it from the allocd list */
	block_status_change(block, block->length, FREE);

	/* coalesce with preceding block */
	if (index > 0) {
		mem_block_t *prev_block;
		prev_block = block_start(block - 1);
		spin_lock_irqsave(&mem->slock, flags);
		coal = islsm_coalesce(prev_block, block);
		spin_unlock_irqrestore(&mem->slock, flags);
	}

	/* coalesce with next block */
	if (index + block->length + 1 < mem->memarray_size) {
		spin_lock_irqsave(&mem->slock, flags);
		(void) islsm_coalesce(block, block + block->length + 1);
		spin_unlock_irqrestore(&mem->slock, flags);
	}

	/* if coalescing has worked with first block, then we don't need
	   to do anything anymore. */
	if (coal)
		goto out;

	/* if no coalescing took place, then we need to insert
	   ourselves into the list of free blocks, in an ordered
	   fashion */
	spin_lock_irqsave(&mem->slock, flags);
	insert_free_block_addr_ordered(&mem->free, block);
	spin_unlock_irqrestore(&mem->slock, flags);
 out:
	FN_EXIT0;
}

EXPORT_SYMBOL(islsm_free);

static inline unsigned
index_of_block(mem_descr_t *mem, mem_block_t *block)
{
	return block - mem->memarray;
}

static inline uint32_t
addr_of_block(mem_descr_t *mem, mem_block_t *block)
{
	return mem->start_addr +
	    (index_of_block(mem, block) * ISLSM_BLOCK_SIZE);
}

/* allocation is first fit */
uint32_t
islsm_alloc(mem_descr_t *mem, size_t size)
{
	unsigned block_size;
	mem_block_t *block;
	unsigned long flags;

	if (!mem->start_addr && !mem->end_addr) {
		printk(KERN_ERR "%s: allocation requested with uninitialized allocator\n",
		       "islsm");
		/* this is the base dma-able memory of the device */
		return 0x20000;
	}

	block_size = (size + ISLSM_BLOCK_SIZE - 1) / ISLSM_BLOCK_SIZE;

	spin_lock_irqsave(&mem->slock, flags);

	islog(L_ALLOC, "must alloc %i blocks\n", block_size);

	block = alloc_first_fit(&mem->free, block_size);
	if (!block) {
		spin_unlock_irqrestore(&mem->slock, flags);
		return 0;
	}
	/* we found a match, we must split the block */
	split_free_block(block, block_size);

	spin_unlock_irqrestore(&mem->slock, flags);

	//insert_alloced_block(alloced);
	/* convert this block into an address */
	return addr_of_block(mem, block);
}

int
islsm_alloc_create(mem_descr_t *mem, uint32_t start, uint32_t end)
{
	unsigned block_num;
	int i;

	block_num = (end - start) / ISLSM_BLOCK_SIZE;
	if (end <= start)
		return -EINVAL;
	mem->start_addr = start;
	mem->end_addr = end;
	mem->memarray_size = block_num;

	mem->memarray = kcalloc(sizeof (mem_block_t), block_num, GFP_KERNEL);
	if (!mem->memarray)
		return -ENOMEM;
	for (i = 0; i < block_num; i++)
		INIT_LIST_HEAD(&(mem->memarray[i].chain));
	INIT_LIST_HEAD(&mem->free);

	block_status_change(&mem->memarray[0], block_num - 1, FREE);
	list_add(&(mem->memarray[0].chain), &mem->free);
	spin_lock_init(&mem->slock);
	return 0;
}

void
islsm_alloc_destroy(mem_descr_t *mem)
{
	unsigned long flags;
	spin_lock_irqsave(&mem->slock, flags);
	mem->start_addr = 0;
	mem->end_addr = 0;
	kfree(mem->memarray);
	spin_unlock_irqrestore(&mem->slock, flags);
}

static void
alloc_dump_state(mem_descr_t *mem)
{
	/* follow & show the chain of free blocks */
	struct list_head *p;
	mem_block_t *current_block;
	/* run through the list */
	islog(L_ALLOC, "*** allocator status ***\n");
	list_for_each(p, &mem->free) {
		mem_block_t *end_block;
		current_block = list_entry(p, mem_block_t, chain);
		islog(L_ALLOC, "free block %x, length %i\n",
		      addr_of_block(mem, current_block),
		      current_block->length + 1);
		/* also check consistency */
		end_block = current_block + current_block->length;
		BUG_ON(current_block->status != FREE);
		BUG_ON(end_block->status != FREE);
		BUG_ON(end_block->length != current_block->length);
	}
}

void
islsm_alloc_test(mem_descr_t *mem)
{
	uint32_t start = 0x1000;
	uint32_t end = 0x6000;
	uint32_t res0, res1, err;
	uint32_t all = end - start;

	islsm_alloc_create(mem, start, end);
	/* alloc more than all memory */
	err = islsm_alloc(mem, all + 1);
	BUG_ON(err != 0);
	res0 = islsm_alloc(mem, all);
	BUG_ON(res0 == 0);
	err = islsm_alloc(mem, 1);
	BUG_ON(err != 0);
	islsm_free(mem, res0);
	alloc_dump_state(mem);
	res0 = islsm_alloc(mem, all / 2);
	alloc_dump_state(mem);
	BUG_ON(res0 == 0);
	res1 = islsm_alloc(mem, all / 2);
	alloc_dump_state(mem);
	BUG_ON(res1 == 0);
	islsm_free(mem, res0);
	/* fail alloc due to not enough space */
	err = islsm_alloc(mem, all / 2 + 1);
	BUG_ON(err != 0);
	/* reassembly below */
	islsm_free(mem, res1);
	/* reassembly above, to be checked */
	alloc_dump_state(mem);
	islsm_alloc_destroy(mem);

	return;
}
