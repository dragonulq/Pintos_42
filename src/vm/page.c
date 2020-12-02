#include <stdbool.h>
#include <stddef.h>
#include "vm/page.h"
#include "lib/kernel/hash.h" 

static struct hash sup_table;

struct page *allocate_page (void *vaddr, bool read_only){
    
    struct thread *t = thread_current ();
    struct page *p = malloc (sizeof (struct page *));
    if (p != NULL) {
      p->addr = pg_round_down (vaddr);
      p->read_only = read_only;
      p->thread = thread_current ();
      p->frame = NULL;     
      p->file = NULL;
    }
  return p;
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

void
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
}	



