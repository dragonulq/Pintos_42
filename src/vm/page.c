#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>
#include "vm/page.h"
#include "lib/kernel/hash.h"
#include "lib/kernel/list.h"
#include "threads/vaddr.h"
#include "vm/frame.h"
#include "userprog/pagedir.h"
#include "string.h"
#include "vm/swap.h"

static bool load_file (void *frame, file_info *f_info);
static bool load_zero (void *frame);
static bool load_swap (void *, page *pg);

/*Allocates memory for a virtual page, initialises it and 
  puts it into the sup_table*/

struct page*
allocate_page (void *vaddr, bool writable, enum page_type type)
{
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
        p->f_info = NULL;
        list_push_back (&t->sup_table, &p->elem); //might need to synch this in the future
    }
    return p;
}

/*Gets a frame, loads the page into it and updates the pagedir*/

bool
load_page (page *pg, void *upage)
{
    bool success;
    struct frame *new_frame = get_frame (PAL_USER | PAL_ZERO);

    list_add_page (pg, new_frame);
    if (pg->page_type == FILE_)
    {
        success = load_file (new_frame->phys_addr, pg->f_info);
    }
    else if (pg->page_type == ZERO)
    {
        success = load_zero (new_frame->phys_addr);
    }
    else
    {
        success = load_swap (new_frame->phys_addr, pg);
    }
    if (success)
    {
        pagedir_clear_page(pg->pagedir, pg->addr);
        pagedir_set_page (pg->pagedir, pg->addr, new_frame->phys_addr, pg->writable);
        pagedir_set_dirty (pg->pagedir, pg->addr, false);
        pagedir_set_accessed (pg->pagedir, pg->addr, true);
        pg->frame = new_frame;
    }
    else
    {
        free_frame (new_frame);
    }
    return success;
}

/*Writes the page to swap*/

bool
unload_page (page *pg)
{
    pg->page_type = SWAP;
    pg->swap_info.index = put_swap (pg->frame_addr);
    pg->frame = NULL;
    pagedir_clear_page (pg->pagedir, pg->addr);
    return true;
}

/*Allocates a new page to allow stack growth*/

bool
new_stack_page (void *addr)
{
    struct page *new_page = allocate_page (addr, true, ZERO);
    if (new_page == NULL)
        return false;
    return load_page (new_page, addr);
}

static bool
load_file (void *frame, file_info *f_info)
{
    file_seek (f_info->file, f_info->ofs);
    int bytes_read = file_read (f_info->file, frame, f_info->read_bytes);
    if (bytes_read != f_info->read_bytes)
    {
        free_frame (frame);
        return false;
    }
    memset (frame + bytes_read, 0, f_info->zero_bytes);
    return true;
}

static bool
load_zero (void* frame)
{
    memset (frame, 0, PGSIZE);
    return true;
}

static bool
load_swap (void *frame, page *pg)
{
    load_swap_table (pg->swap_info.index, frame);
    free_swap (pg->swap_info.index);
    return true;
}

/*Finds the page which starts at address pg in sup_table */

page*
find_page_sup_table (void *pg)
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

/*Initialise the file_info struct */

void
file_info_init (file_info *f, struct file *file, size_t ofs,
                size_t read_bytes, size_t zero_bytes, void *upage, bool writable)
{
    f->file = file;
    f->ofs = ofs;
    f->read_bytes = read_bytes;
    f->zero_bytes = zero_bytes;
    f->upage = upage;
    f->writable = writable;
}

void deallocate_page (void *vaddr);
bool lock_page (const void *, bool will_write);
void unlock_page (const void *);
void page_exit (void);
bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);
