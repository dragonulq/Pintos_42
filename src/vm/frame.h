#ifndef VM_FRAME_H
#define VM_FRAME_H

#include "threads/palloc.h"
#include "threads/thread.h"
#include "threads/synch.h"
#include <hash.h>

// A physical frame structure
struct frame {
    struct lock lock;           // Prevent simultaneous access. 
    void *kaddr_base;           // Kernel virtual base address.
    struct page *page;          // Mapped process page, if any.
    struct hash_elem hash_elem; // Hash element for the hash frame table.
    struct list_elem list_elem; // List element for eviction list
    bool pinned;                // Prevent a frame from being evicted
  };

void init_frame (void);
void free_frame (struct frame *);
void *get_frame (enum palloc_flags flag);
void lock_frame (struct page *);
void unlock_frame (struct frame *);
struct frame *get_next_victim (void);
void pin_frame (void *addr);
void unpin_frame (void *addr);

//struct frame *find_free_frame (size_t i, struct page *page);

#endif
