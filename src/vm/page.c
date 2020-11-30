#include <stdbool.h>
#include <stddef.h>
#include "vm/page.h"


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

bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);
