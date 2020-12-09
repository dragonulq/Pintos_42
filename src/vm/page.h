#ifndef PAGE_H
#define PAGE_H

#include "threads/synch.h"

struct page {

    void *addr;             // User virtual address
    bool read_only;         // Read-only page
    struct thread *thread;  // Owning thread
    uint32_t *pagedir;

    struct frame *frame;    // Frame this page is allocated to
    struct file *file;      // File this page holds data for
    struct list_elem frame_elem; // Frame element for mapping page to frame
};

struct page *allocate_page (void *, bool read_only);
void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);

void page_exit (void);

bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);

#endif
