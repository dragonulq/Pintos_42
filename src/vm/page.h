#ifndef PAGE_H
#define PAGE_H

#include "threads/synch.h"
#include "lib/kernel/hash.h"

/*struct page {

    void *addr;             // User virtual address
    bool read_only;         // Read-only page
    struct thread *thread;  // Owning thread
    struct frame *frame;    // Frame this page is allocated to
    struct file *file;      // File this page holds data for
    bool loaded;
    bool writable;
}; might come back to this*/ 
//might need to add a status to this
typedef struct sup_table_entry {
    //struct page *page;
    void *addr;             // User virtual address
    bool read_only;         // Read-only page
    struct thread *thread;  // Owning thread
    struct frame *frame;    // Frame this page is allocated to
    struct file *file;      // File this page holds data for
    bool loaded;
    bool writable;
    
    uint32_t *pagedir;
    bool dirty;
    bool accessed;    
    struct hash_elem h_elem;
};	

struct page *allocate_page (void *, bool read_only);
void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);

void page_exit (void);

bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);

void init_sup_table (void);

#endif
