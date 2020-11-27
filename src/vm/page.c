#include <stdbool.h>


struct page *allocate_page (void *a, bool read_only);
void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);

void page_exit (void);

bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);
