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

#define MAX_ARGC 3

static struct lock file_lock;

typedef struct system_call {
    char *name;
    void (*func) (int *arg_ptr, struct intr_frame *f);
    int argc;
}system_call;

static void halt (int *arg_ptr, struct intr_frame *f/* static void*/);
static void exit (int *arg_ptr , struct intr_frame *f    /*int status*/);
static void exec (int *arg_ptr , struct intr_frame *f    /*const char *cmd_line*/);
static void wait (int *arg_ptr , struct intr_frame *f    /* pid_t pid*/);
static void create (int *arg_ptr , struct intr_frame *f    /* const char *file, unsigned initial_size*/);
static void remove (int *arg_ptr , struct intr_frame *f    /*const char *file*/);
static void open (int *arg_ptr , struct intr_frame *f    /*const char *file*/);
static void filesize (int *arg_ptr , struct intr_frame *f    /*int fd*/);
static void read (int *arg_ptr , struct intr_frame *f    /*int fd, static void *buffer, unsigned size*/);
static void write (int *arg_ptr , struct intr_frame *f    /*int fd, const static void *buffer, unsigned size*/);
static void seek (int *arg_ptr , struct intr_frame *f    /*int fd, unsigned position*/);
static void tell (int *arg_ptr , struct intr_frame *f    /*int fd*/);
static void close (int *arg_ptr , struct intr_frame *f    /*int fd*/);

void check_ptr (const void* vaddr);
void check_str (const char *str);
void check_buffer (const void* buffer, unsigned size);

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
        args[i] =  (void *) *(arg_pos);
    }

}
/*Might need to rewrite the dereferencing*/
static void
syscall_handler (struct intr_frame *f)
{
    /*check pointer*/
    //check_ptr (f);
    check_ptr (f->esp);
    int *arg_ptr = (int *) malloc (MAX_ARGC);
    get_args (arg_ptr, f);
    int system_call_no = *((int *) (f->esp));
    system_calls[system_call_no].func (arg_ptr, f);
    //func (arg_ptr);
    //free (arg_ptr);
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
    if(file_lock.holder != thread_current ())
        lock_acquire (&file_lock);
}

void
filesys_unlock (void)
{
    if(file_lock.holder == thread_current ())
        lock_release (&file_lock);
}

static void
exec (int *arg_ptr, struct intr_frame *f)
{
    char *cmd_line = *((char **) arg_ptr);
    check_str(cmd_line);
    filesys_lock ();
    pid_t pid = process_execute (cmd_line);
    filesys_unlock ();
    f->eax = pid;
}

static void
wait (int *arg_ptr, struct intr_frame *f)
{
    //check..
    pid_t pid = *arg_ptr;
    f->eax = process_wait (pid);
}

static void
create (/*const char *file, unsigned initial_size*/int *arg_ptr, struct intr_frame *f)
{
    char *file = *((char **) arg_ptr);
    unsigned initial_size = *((unsigned *) (arg_ptr + 1));
    check_str(file);
    filesys_lock ();
    bool result = filesys_create (file, initial_size);
    filesys_unlock ();
    f->eax = result;
}

/*Not finished*/
static void
remove (/*const char *file*/int *arg_ptr , struct intr_frame *f    )
{
    char *file = *((char **) arg_ptr);
    check_str(file);
    filesys_lock ();
    bool result = filesys_remove (file);
    filesys_unlock ();
    f->eax = result;
}

static void
filesize (int *arg_ptr , struct intr_frame *f    )
{
    int fd = *arg_ptr;
    filesys_lock ();
    struct file *file = get_file_from_descriptor (fd);
    if (file == NULL)
    {
        filesys_unlock ();
        f->eax = -1;//Default error code?
        return;
    }
    int result = file_length (file);
    filesys_unlock ();
    f->eax = result;
}

static void
open (/*const char *file*/int *arg_ptr , struct intr_frame *f    )
{
    char *file = *((char **) arg_ptr);
    check_str(file);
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

/*Might not be finished*/
static void
read (int *arg_ptr/*int fd, void *buffer, unsigned size*/ , struct intr_frame *f    )
{
    int fd = *arg_ptr;
    char *buffer = *((char **) (arg_ptr + 1));
    unsigned size = *((unsigned *) (arg_ptr + 2));
    check_buffer(buffer, size);
    int bytes_read = -1;
    file *file = get_file_from_descriptor (fd);
    if (fd == STDIN_FILENO)
    {
        //char *buffer_aux = (char*) buffer;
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
        filesys_lock (); //lock only when not reading from console?
        bytes_read = file_read (file, buffer, size);
        filesys_unlock ();
    }
    f->eax = bytes_read;
}

static void
write (int *arg_ptr/*int fd, const void *buffer, unsigned size*/ , struct intr_frame *f    )
{
    int fd = *arg_ptr;
    char *buffer = *((char **) (arg_ptr + 1));
    unsigned size = *((unsigned *) (arg_ptr + 2));
    check_buffer(buffer, size);
    uint32_t bytes_written = 0;
    if (fd != STDOUT_FILENO)
    {
        filesys_lock ();
        file *file = get_file_from_descriptor (fd);
        bytes_written = file_write (file, buffer, size);
        filesys_unlock ();
    }
    else
    {
        bytes_written = size;
        char *console = (char*) buffer;
        putbuf (console, size);
    }
    //f->eax = bytes_written;
}

static void
seek (/*int fd, unsigned position*/int *arg_ptr, struct intr_frame *f UNUSED)
{
    int fd = *arg_ptr;
    unsigned position = *((unsigned *) (arg_ptr + 1));
    filesys_lock ();
    file *file = get_file_from_descriptor (fd);
    file_seek (file, position);
    filesys_unlock ();
}

static void
tell (int *arg_ptr/*int fd*/ , struct intr_frame *f    )
{
    int fd = *arg_ptr;
    filesys_lock ();
    file *file = get_file_from_descriptor (fd);
    int result = file_tell (file);
    filesys_unlock ();
    f->eax = result;
}

static void
close (/*int fd*/int *arg_ptr , struct intr_frame *f UNUSED)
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
    if (!is_user_vaddr(vaddr))
    {
        exit (&error, NULL);
    }
    /*void *ptr = pagedir_get_page (thread_current ()->pagedir, vaddr);
    if (!ptr)
    {
        exit (&error, NULL);
    }*/
}
/*
void
check_str (const char *str)
{
    while (is_user_vaddr (str)
           && pagedir_get_page(thread_current ()->pagedir, str) != NULL)
    {
        while ((uintptr_t) str % PGSIZE != 0)
        {
            if (*str == '\0')
            {
                return;
            }
            str++;
        }
        str++;
    }

   // exit (-1);
}*/

void
check_str (const char *str)
{
    int error = -1;
    while (is_user_vaddr (str))
    {
        void *ptr = pagedir_get_page (thread_current ()->pagedir, str);
        if (!ptr)
        {
            exit (&error, NULL);
        }
        while ((uintptr_t) str % PGSIZE != 0)
        {
            if (*str == '\0')
            {
                return;
            }
            str++;
        }
        str++;
    }
    exit (&error, NULL);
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
    /*Finding the file descriptor in the thread's list*/

    for (; e != list_end (&curr->file_descriptors); e = list_next (e))
    {
        descriptor = list_entry (e, struct file_descriptor, elem);
        int value = descriptor->id;
        if (value == fd)
            return descriptor->file;
    }
    PANIC ("No file for this descriptor!\n");//?
    return NULL;
}      






