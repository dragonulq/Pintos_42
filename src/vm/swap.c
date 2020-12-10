#include <stdio.h>
#include <string.h>
#include <hash.h>
#include "vm/swap.h"
#include "devices/block.h"
#include "threads/synch.h"
#include "threads/palloc.h"
#include "threads/vaddr.h"
#include <bitmap.h>

#define BLOCKS_NO (PGSIZE / BLOCK_SECTOR_SIZE)

static size_t swap_size = 0;
static struct block *swap_block;
static struct lock swap_lock;
static struct bitmap *swap_bitmap;

void init_swap () 
{
    swap_block = block_get_role (BLOCK_SWAP);
    swap_size = block_size (swap_block);
    swap_bitmap = bitmap_create (swap_size);
    lock_init (&swap_lock);
}

int put_swap (void *addr) 
{
    lock_acquire (&swap_lock);
    int index = bitmap_scan_and_flip (swap_bitmap, 0, BLOCKS_NO, false);
    int i = index;
    
    for (int offset = 0; offset < BLOCKS_NO; offset++) {
        block_write (swap_block, i, addr + offset * BLOCK_SECTOR_SIZE);
        i++;
    }
    lock_release (&swap_lock);
    return index;
}

void load_swap_table (int i, void *addr) 
{
    lock_acquire (&swap_lock);

    for (int offset = 0; offset < BLOCKS_NO; offset++) {
        block_read (swap_block, i, addr + offset * BLOCK_SECTOR_SIZE);
        i++;
    }

    lock_release (&swap_lock);
}

void free_swap (int i)
{
    lock_acquire (&swap_lock);

    for (int offset = 0; offset < BLOCKS_NO; offset++) {
        bitmap_reset (swap_bitmap, i);
        i++;
    }
    lock_release (&swap_lock);
}
