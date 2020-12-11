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
//#include "vm/swap.h"

static bool load_file (void *frame, file_info *f_info);
static bool load_zero (void *frame);
static bool load_swap (void *, page *pg);
static file_info* position_to_write_at (struct list *file_infos, void *upage);
/*static bool load_files (struct page *pg, void *frame);*/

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

bool
unload_page (page *pg)
{
    //pg->page_type = SWAP;
    //pg->swap_info.index = put_swap (pg->frame_addr);
    //pg->frame = NULL;
    //pagedir_clear_page (pg->pagedir, pg->addr);
    PANIC("NOT WORKING YET");
    return true;
}

/*static bool
load_files (struct page *pg, void *frame)
{
    bool result = true;
    struct list_elem *e = list_begin (&pg->f_infos);
    struct list_elem *end = list_end (&pg->f_infos);
    for (; e != end; e = list_next (e))
    {
        file_info *f = list_entry (e, file_info, f_elem);
        bool loaded = load_file (frame, f);
        result = result && loaded;
        pg->writable = pg->writable || f->writable;
    }
    return result;
}*/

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
    //load_swap_table (pg->swap_info.index, frame);
    //free_swap (pg->swap_info.index);
    return true;
}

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

static file_info*
position_to_write_at (struct list *file_infos, void *upage)
{
    struct list_elem *e = list_begin (file_infos);
    struct list_elem *end = list_end (file_infos);
    for (; e != end; e = list_next (e))
    {
        file_info *f = list_entry (e, file_info, f_elem);
        if (f->upage == upage)
        {
            return f;
        }

    }
    return NULL;
}

void deallocate_page (void *vaddr);

bool lock_page (const void *, bool will_write);
void unlock_page (const void *);

void page_exit (void);
bool page_in (void *fault_addr);
bool page_out (struct page *);
bool page_recent (struct page *);











