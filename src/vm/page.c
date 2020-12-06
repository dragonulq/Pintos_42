#include <stdbool.h>
#include <stddef.h>
#include "vm/page.h"
#include "lib/kernel/hash.h" 
#include "lib/kernel/list.h"
#include "threads/vaddr.h"
#include "vm/frame.h"
#include "userprog/pagedir.h"
#include "string.h"
#include <stdio.h>


static bool load_file (page *pg, void *frame);
static bool load_zero (void *frame);
static bool load_swap (page *pg);

struct page *allocate_page (void *vaddr, bool writable, enum page_type type){
    
    struct thread *t = thread_current ();
    struct page *p = malloc (sizeof (struct page));
    if (p != NULL) {
      p->addr = pg_round_down (vaddr);
      p->writable = writable;
      p->thread = thread_current ();
      p->frame = NULL;     
      p->pagedir = t->pagedir;
      p->page_type = type;
      p->dirty = false;
      p->accessed = false;
      p->f_info.file = NULL;
      p->f_info.ofs = 0;
      p->f_info.read_bytes = 0;
      p->f_info.zero_bytes = 0;
      list_push_back (&t->sup_table, &p->elem);//might need to synch this in the future
    }
    return p;
}

bool
load_page (page *pg)
{
    bool success;
    void* new_frame = get_frame (PAL_USER | PAL_ZERO);
    if (pg->page_type == FILE_)
    {
        success = load_file (pg, new_frame);
    }
    else if (pg->page_type == ZERO)
    {
	    success = load_zero (new_frame);
    }
    else 
    {
        success = load_swap (pg);
    }
    if (success)
    {
	pagedir_get_page (pg->pagedir, pg->addr) == NULL &&
        pagedir_set_page (pg->pagedir, pg->addr, new_frame, pg->writable);
        pagedir_set_dirty (pg->pagedir, pg->addr, false);
        pagedir_set_accessed (pg->pagedir, pg->addr, true);
    }
    else
    {
        free_frame (new_frame);
    }	    
    return success;    
}

bool
new_stack_page (void *addr)
{
    struct page *new_page = allocate_page (addr, true, ZERO);
    if (new_page == NULL)
	return false;    
    //struct list *sup_page_table;
    bool success = load_page(new_page);
    return success;
}

static bool
load_file (page *pg, void *frame)
{
    file_seek (pg->f_info.file, pg->f_info.ofs);
    int bytes_read = file_read (pg->f_info.file, frame, pg->f_info.read_bytes);
    if (bytes_read !=  pg->f_info.read_bytes)
    {
        free_frame (frame);
        return false;	
    }
    memset (frame + bytes_read, 0, pg->f_info.zero_bytes);    
    return true;	
}	
	
static bool
load_zero (void* frame)
{
    memset (frame, 0, PGSIZE);    	
    return true;
}	

static bool
load_swap (page *pg)
{
    printf ("SWAPPING NOT IMPLEMENTED YET!");
    return true;    
}

page*
find_page_sup_table (page *pg)
{
    lock_acquire (&thread_current ()->lock_table);
    struct list *sup_table = &thread_current ()->sup_table;
    struct list_elem *e = list_begin (sup_table);
    struct list_elem *end = list_end (sup_table);
    page *result = NULL;
    for (; e != end; e = list_next (e))
    {
	result = list_entry (e, struct page, elem);
        if (result->addr == pg)
	    break;
        result = NULL;	
    }	    
    lock_release (&thread_current ()->lock_table);
    return result;    
}	

void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);

void page_exit (void);
int sup_table_hash (struct hash_elem *entry);
bool sup_table_less (struct hash_elem *fst, struct hash_elem *snd);
bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);










