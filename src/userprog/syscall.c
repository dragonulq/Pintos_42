#include "userprog/syscall.h"
#include <stdio.h>
#include <stdlib.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "filesys/file.h"
#include "filesys/file_descriptor.h"
#include "tests/devices/tests.h"
#include "threads/vaddr.h"
#include "threads/malloc.h"
#include "devices/shutdown.h"
#include "filesys/filesys.h"
#include "devices/input.h"
#include "userprog/pagedir.h"
#include "userprog/process.h"
#include "vm/page.h"
#include "vm/mmap.h"

#define MAX_ARGC 3

static struct lock file_lock;
static mapid_t next_mapid = 0;
static struct lock *mapid_lock;

typedef struct system_call {
    char *name;
    void (*func) (int *arg_ptr, struct intr_frame *f);
    int argc;
}system_call;

static void halt (int *arg_ptr, struct intr_frame *f);
static void exit (int *arg_ptr , struct intr_frame *f);
static void exec (int *arg_ptr , struct intr_frame *f);
static void wait (int *arg_ptr , struct intr_frame *f);
static void create (int *arg_ptr , struct intr_frame *f);
static void remove (int *arg_ptr , struct intr_frame *f);
static void open (int *arg_ptr , struct intr_frame *f);
static void filesize (int *arg_ptr , struct intr_frame *f);
static void read (int *arg_ptr , struct intr_frame *f);
static void write (int *arg_ptr , struct intr_frame *f);
static void seek (int *arg_ptr , struct intr_frame *f);
static void tell (int *arg_ptr , struct intr_frame *f);
static void close (int *arg_ptr , struct intr_frame *f);
static mapid_t get_new_mapid(void);


static const system_call system_calls[] = {
        {"halt" , halt , 0},
        {"exit" , exit , 1},
        {"exec" , exec , 1},
        {"wait" , wait , 1},
        {"create" , create , 2},
        {"remove" , remove , 1},
        {"open" , open , 1},
        {"filesize" , filesize , 1},
        {"read" , read , 3},
        {"write" , write , 3},
        {"seek" , seek , 2},
        {"tell" , tell , 1},
        {"close" , close , 1}
};

static void syscall_handler (struct intr_frame *);
void filesys_lock (void);
void filesys_unlock (void);
static file* get_file_from_descriptor (int fd);

void
syscall_init (void)
{
    lock_init (&file_lock);
    //lock_init(&mapid_lock);
    intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
get_args (int *args, struct intr_frame *f)
{
    int system_call_no = *((int *) (f->esp));
    int argc = system_calls[system_call_no].argc;
    for (int i = 0;i < argc;i++)
    {
        int32_t* arg_pos = (int32_t *) f->esp + i + 1;
        check_ptr (arg_pos);
        args[i] = *(arg_pos);
    }

}

static void
syscall_handler (struct intr_frame *f)
{
    check_ptr (f->esp);
    int *arg_ptr = (int *) malloc (MAX_ARGC);
    get_args (arg_ptr, f);
    int system_call_no = *((int *) (f->esp));
    system_calls[system_call_no].func (arg_ptr, f);
    free (arg_ptr);
}

static void
halt (int *arg_ptr UNUSED, struct intr_frame *f UNUSED)
{
    shutdown_power_off ();
}

static void
exit (int *arg_ptr, struct intr_frame *f UNUSED)
{
    int status = *arg_ptr;
    thread_current ()->process->return_status = status;
    thread_exit ();
}

void
filesys_lock (void)
{
    if (file_lock.holder != thread_current ())
        lock_acquire (&file_lock);
}

void
filesys_unlock (void)
{
    if (file_lock.holder == thread_current ())
        lock_release (&file_lock);
}

static void
exec (int *arg_ptr, struct intr_frame *f)
{
    char *cmd_line = *((char **) arg_ptr);
    check_str(cmd_line);
    check_page_ptr(cmd_line);
    pid_t pid = process_execute (cmd_line);
    f->eax = pid;
}

static void
wait (int *arg_ptr, struct intr_frame *f)
{
    pid_t pid = *arg_ptr;
    f->eax = process_wait (pid);
}

static void
create (int *arg_ptr, struct intr_frame *f)
{
    char *file = *((char **) arg_ptr);
    unsigned initial_size = *((unsigned *) (arg_ptr + 1));
    check_str(file);
    check_page_ptr(file);
    filesys_lock ();
    bool result = filesys_create (file, initial_size);
    filesys_unlock ();
    f->eax = result;
}

static void
remove (int *arg_ptr , struct intr_frame *f)
{
    char *file = *((char **) arg_ptr);
    check_str(file);
    check_page_ptr(file);
    filesys_lock ();
    bool result = filesys_remove (file);
    filesys_unlock ();
    f->eax = result;
}

static void
filesize (int *arg_ptr, struct intr_frame *f)
{
    int fd = *arg_ptr;
    filesys_lock ();
    struct file *file = get_file_from_descriptor (fd);
    if (file == NULL)
    {
        filesys_unlock ();
        f->eax = -1;
        return;
    }
    int result = file_length (file);
    filesys_unlock ();
    f->eax = result;
}

static void
open (int *arg_ptr , struct intr_frame *f)
{
    char *file = *((char **) arg_ptr);
    check_str(file);
    check_page_ptr(file);
    int result = -1;
    filesys_lock ();
    struct file *opened = filesys_open (file);
    if (opened == NULL)
    {
        filesys_unlock ();
        f->eax = result;
        return;
    }
    file_descriptor *descriptor = malloc (sizeof (file_descriptor));
    if (descriptor == NULL)
    {
        filesys_unlock ();
        PANIC ("Could not allocate memory!\n");
    }
    struct thread *curr = thread_current ();
    result = descriptor->id = curr->process->next_fd_id++;
    descriptor->file = opened;
    list_push_back (&curr->file_descriptors, &descriptor->elem);
    filesys_unlock ();
    f->eax = result;
}

static void
read (int *arg_ptr, struct intr_frame *f    )
{
    int fd = *arg_ptr;
    char *buffer = *((char **) (arg_ptr + 1));
    unsigned size = *((unsigned *) (arg_ptr + 2));
    check_buffer(buffer, size);
    check_page_ptr(buffer);
    int bytes_read = -1;
    file *file = get_file_from_descriptor (fd);
    int error = -1;
    if (file == NULL)
        exit (&error, NULL);
    if (fd == STDIN_FILENO)
    {
        int idx = 0;
        while (size--)
        {
            buffer[idx] = input_getc ();
            idx++;
            bytes_read++;
        }
    }
    else
    {
        filesys_lock (); 
        bytes_read = file_read (file, buffer, size);
        filesys_unlock ();
    }
    f->eax = bytes_read;
}

static void
write (int *arg_ptr, struct intr_frame *f)
{
    int fd = *arg_ptr;
    char *buffer = *((char **) (arg_ptr + 1));
    unsigned size = *((unsigned *) (arg_ptr + 2));
    check_buffer(buffer, size);
    check_page_ptr(buffer);
    uint32_t bytes_written = 0;
    if (fd != STDOUT_FILENO)
    {
        filesys_lock ();
        file *file = get_file_from_descriptor (fd);
        int error = -1;
        if (file == NULL)
            exit (&error, NULL);
        bytes_written = file_write (file, buffer, size);
        filesys_unlock ();
    }
    else
    {
        bytes_written = size;
        char *console = (char*) buffer;
        putbuf (console, size);
    }
    f->eax = bytes_written;
}

static void
seek (int *arg_ptr, struct intr_frame *f UNUSED)
{
    int fd = *arg_ptr;
    unsigned position = *((unsigned *) (arg_ptr + 1));
    filesys_lock ();
    file *file = get_file_from_descriptor (fd);
    file_seek (file, position);
    filesys_unlock ();
}

static void
tell (int *arg_ptr, struct intr_frame *f    )
{
    int fd = *arg_ptr;
    filesys_lock ();
    file *file = get_file_from_descriptor (fd);
    int result = file_tell (file);
    filesys_unlock ();
    f->eax = result;
}

static void
close (int *arg_ptr , struct intr_frame *f UNUSED)
{
    int fd = *arg_ptr;
    struct thread *curr = thread_current ();
    struct list_elem *elm = list_begin (&curr->file_descriptors);
    filesys_lock ();
    for (;elm != list_end (&curr->file_descriptors); elm = list_next (elm) )
    {
        file_descriptor *descriptor = list_entry (elm, file_descriptor, elem);
        int id = descriptor->id;
        if (id == fd)
        {
            file_close (get_file_from_descriptor (fd));
            list_remove (elm);
            free (descriptor);
            break;
        }
    }
    filesys_unlock ();
}

void
check_ptr (const void *vaddr)
{
    int error = -1;
    if (!is_user_vaddr(vaddr) || vaddr < ((void *) 0x08048000))
    {
        exit (&error, NULL);
    }
    /*void *ptr = pagedir_get_page(thread_current()->pagedir, vaddr);
    if (!ptr)
    {
        exit (&error, NULL);
    }*/


}

void
check_str (const void* str)
{
    check_ptr (str);
    for (; * (char *) get_page_ptr(str) != 0; str = (char *) str + 1);
}

int
get_page_ptr(const void *vaddr)
{
    int error = -1;
    void *ptr = pagedir_get_page(thread_current()->pagedir, vaddr);
    if (!ptr)
    {
        exit (&error, NULL);
    }
    return (int)ptr;
}

void
check_page_ptr(const void *vaddr)
{
    int error = -1;
    void *ptr = pagedir_get_page(thread_current()->pagedir, vaddr);
    if (!ptr)
    {
        exit (&error, NULL);
    }
}

void
check_buffer(const void* buffer, unsigned size)
{
    char* buff = (char *)buffer;
    for (unsigned i = 0 ; i < size; i++)
    {
        check_ptr ((const void*) buff);
        buff++;
    }
}

file*
get_file_from_descriptor (int fd)
{
    struct thread *curr = thread_current ();
    struct list_elem *e = list_begin (&curr->file_descriptors);
    file_descriptor *descriptor;

    for (; e != list_end (&curr->file_descriptors); e = list_next (e))
    {
        descriptor = list_entry (e, struct file_descriptor, elem);
        int value = descriptor->id;
        if (value == fd)
            return descriptor->file;
    }
    return NULL;
}

/*
// creates a memory mapped file
mapid_t 
mmap (int fd, void *addr)
{

    filesys_lock();
    struct file *file_to_map = get_file_from_descriptor(fd);
    struct file *file_ref = file_reopen(file_to_map);
    filesys_unlock();

    size_t size = file_length(file_ref);

    // checking size, file_ref and address to 
    // ensure creating a mapped file is valid

    if(file_ref == NULL || size <= 0){
        return -1;
    }
    if(fd == STDIN_FILENO || fd == STDOUT_FILENO){
        return -1;
    }
    if(addr == NULL || addr == 0){
        return -1;
    }    
    if(pg_ofs(addr) != 0){
        return -1;
    }
    // file needs spliting into pages of PGSIZE
    // we do this until we hit a page that already
    // exists or fully allocate  

    void *curr_addr = addr;
    
    while (size) {
        // still more file to allocate
        size_t size_to_allocate;
        size_t size_beyond_page;

        if(size >= PGSIZE){
            // there is atleast a page
            // worth of file left 
            size_to_allocate = PGSIZE;
            size_beyond_page = 0;
        }else{
            // only some of the file left
            // allocate what is there
            // zero the rest

            size_to_allocate = size;
            size_beyond_page = PGSIZE - size;
        }
        if(find_page_sup_table(curr_addr) != NULL){
            // allocation has failed as
            // we can't allocate contiguously
            return -1;
        }
        // allocate new page acordingly
        allocate_page(curr_addr, true, FILE_);

        // move on
        curr_addr += PGSIZE;
        size -= size_to_allocate;
    }
    
    mapid_t mapid = get_new_mapid();
    // get new mapid
    insert_mmfile (mapid, fd, addr, curr_addr);
    // insert into mmfile hash
    return mapid;

}

static mapid_t
get_new_mapid(void)
{
  lock_acquire(mapid_lock);
  mapid_t new_id = next_mapid++;
  lock_release(mapid_lock);
  return new_id;
}


void munmap (mapid_t mapping){
    struct mmfile *mapped_file = find_mmfile(mapping);
    struct file *file = get_file_from_descriptor(mapped_file->fd);
    int error = -1;
    if(mapped_file == NULL){
        exit (&error, NULL);        
    } 

    void *page_addr = mapped_file->start_addr;

    // need to free each page of the file
    while(page_addr < mapped_file->end_addr){ 
        struct page *file_page = find_page_sup_table(page_addr);
        if(file_page == NULL){
            continue;
        }
        if(pagedir_is_dirty(file_page->pagedir, page_addr)){
            // write a PGSIZE amount of data
            // from the page into the file at 
            // the page's offset
            file_write_at(file, file_page, PGSIZE, page_addr);
        }
        deallocate_page(file_page);

        page_addr += PGSIZE;
    }
    delete_mmfile(mapping);    
}
*/






