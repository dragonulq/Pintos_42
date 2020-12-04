#ifndef PAGE_H
#define PAGE_H

#include "threads/synch.h"
#include "lib/kernel/list.h"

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
    struct thread *thread;  // Owning thread
    struct frame *frame;    // Frame this page is allocated to
    bool loaded;
    bool writable;
    file_info f_info;
    uint32_t *pagedir;
    bool dirty;
    bool accessed;    
    struct list_elem elem;
};	

struct page *allocate_page (void *, bool writable);
void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);
bool load_page (page *page);
bool new_stack_page (void *addr);
page* find_page_sup_table (page *pg);
void page_exit (void);

#endif
