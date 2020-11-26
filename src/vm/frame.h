#include "threads/synch.h"

// A physical frame structure
struct frame{
    struct lock lock;           // Prevent simultaneous access. 
    void *base;                 // Kernel virtual base address.
    struct page *page;          // Mapped process page, if any.
  };

void frame_init (void);

void lock_frame (struct page *);

void free_frame (struct frame *);
void unlock_frame (struct frame *);