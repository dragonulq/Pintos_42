#ifndef PAGE_H
#define PAGE_H

#include "threads/synch.h"
#include "lib/kernel/list.h"
#include "threads/malloc.h"
#include "threads/thread.h"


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
    struct list_elem f_elem;
    bool writable;
    int pos;                 // page position in which we start writing    
    void *upage;             // The address at which the fault occured
} file_info;

typedef struct page {
    enum page_type page_type; 	
    void *addr;             // User virtual address
    struct thread *thread;  // Owning thread
    uint32_t *pagedir;
    struct list_elem frame_elem; // Frame element for mapping page to frame
    struct frame *frame;    // Frame this page is allocated to
    void *frame_addr;
    bool loaded;
    bool writable;
    struct list f_infos;
    bool dirty;
    bool accessed;    
    struct list_elem elem;
    struct {
        int index;
    } swap_info;
} page;

struct page *allocate_page (void *, bool writable, enum page_type type);
void deallocate_page (void *vaddr);
void file_info_init (file_info *f, struct file *file, size_t ofs, 
		     size_t read_bytes, size_t zero_bytes, size_t pos, void *upage, bool writable);
bool lock_page (const void *, bool will_write);
void unlock_page (const void *);
bool load_page (struct page *page, void *upage);
bool new_stack_page (void *addr);
struct page* find_page_sup_table (void *pg);
void page_exit (void);

#endif
