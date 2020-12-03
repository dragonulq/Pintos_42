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

enum page_type {
    FILE_,
    ZERO,
    SWAP
};

typedef struct file_info {
    struct file *file;
    size_t ofs;
    size_t read_bytes;
    size_t zero_bytes;
};	

typedef struct page {
    enum page_type page_type; 	
    void *addr;             // User virtual address
    bool read_only;         // Read-only page
    struct thread *thread;  // Owning thread
    struct frame *frame;    // Frame this page is allocated to
    struct file *file;      // File this page holds data for
    bool loaded;
    bool writable;
    file_info f_info;
    uint32_t *pagedir;
    bool dirty;
    bool accessed;    
    struct list_elem elem;
};	

struct page *allocate_page (void *, bool read_only);
void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);
bool load_page (page *page);
page* find_page_sup_table (page *pg);

void page_exit (void);

/*bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);*/

#endif
