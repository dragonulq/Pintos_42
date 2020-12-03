#include <stdbool.h>
#include <stddef.h>
#include "vm/page.h"
#include "lib/kernel/hash.h" 

static bool load_file (page *pg);
static bool load_zero (void *frame);
static bool load_swap (page *pg);

struct page *allocate_page (void *vaddr, bool writable){
    
    struct thread *t = thread_current ();
    struct page *p = malloc (sizeof (struct page));
    if (p != NULL) {
      p->addr = pg_round_down (vaddr);
      p->writable = writable;
      p->thread = thread_current ();
      p->frame = NULL;     
      p->pagedir = t->pagedir;
      p->page_type = page_type;
      p->dirty = false;
      p->accessed = false;
      p->f_info.file = NULL;
      p->f_info.ofs = 0;
      p->f_info.read_bytes = 0;
      p->f_info.zero_bytes = 0;
    }
    return p;
}

bool
load_page (page *pg, void *frame)
{
    void* new_frame = get_frame (PAL_USER | PAL_ZERO);
    if (pg->page_type == FILE_)
    {
        success = load_file (pg, frame);
    }
    else if (pg->page_type == ZERO)
    {
	success = load_zero (frame);
    }
    else 
    {
        success = load_swap (pg, frame);
    }
    if (success)
    {
        pagedir_set_page (pg->pagedir, pg, new_frame, pg->writable);   
	pagedir_set_dirty (pg->pagedir, pg, false);
	pagedir_set_accessed (pg->pagedir, pg, true);
    }
    else
    {
        free_frame (new_frame);
    }	    
    return success;    
}

static bool
load_file (page *pg, void *frame)
{
    file_seek (pg->f_info.file, pg->f_info.ofs);
    int bytes_read = file_read (pg->f_info.file, frame, read_bytes);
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






/*void
init_sup_table (void)
{
   hash_init (&sup_table, sup_table_hash, sup_table_less, NULL);
}

int
sup_table_hash (struct hash_elem *e)
{
    sup_table_entry *t_entry = hash_entry (e, sup_table_entry, h_elem);
    return hash_int (t_entry->page);
}

bool
sup_table_less (struct hash_elem *fst, struct hash_elem *snd)
{
    sup_table_entry *t_fst = hash_entry (fst, sup_table_entry, h_elem);
    sup_table_entry *t_snd = hash_entry (snd, sup_table_entry, h_elem);
    return t_fst->page->addr < t_snd->page->addr; //maybe order them taking into account dirty,accessed	
}	*/



