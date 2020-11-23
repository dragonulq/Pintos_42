#include "userprog/process.h"
#include <debug.h>
#include <inttypes.h>
#include <round.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "userprog/gdt.h"
#include "userprog/pagedir.h"
#include "userprog/tss.h"
#include "filesys/directory.h"
#include "filesys/file.h"
#include "filesys/filesys.h"
#include "threads/flags.h"
#include "threads/init.h"
#include "threads/interrupt.h"
#include "threads/palloc.h"
#include "threads/thread.h"
#include "threads/malloc.h"
#include "threads/vaddr.h"
#include "threads/synch.h"
#include "threads/thread.h"
#include "userprog/syscall.h"
#include "lib/user/syscall.h"

#define ARGS_LIMIT 4096

static thread_func start_process NO_RETURN;
static bool load (const char *cmdline, void (**eip) (void), void **esp);
process* get_process_from_tid (tid_t tid);
static struct thread* get_thread_from_tid (tid_t tid);
bool is_direct_child (pid_t child_tid);
void termination_message (int exit_status, const char *name);
void init_pid_with_elem (pid_with_elem *pid_elem, pid_t pid);
void update_own_handler (void);
void update_children_handlers (void);



/* Starts a new thread running a user program loaded from
   FILENAME.  The new thread may be scheduled (and may even exit)
   before process_execute() returns.  Returns the new process's
   thread id, or TID_ERROR if the thread cannot be created. */

tid_t
process_execute (const char *file_name) 
{
    char *fn_copy;
    tid_t tid;

    // Make a copy of FILE_NAME.
    // Otherwise there's a race between the caller and load(). 
    fn_copy = palloc_get_page (0);
    if (fn_copy == NULL)
        return TID_ERROR;
    strlcpy (fn_copy, file_name, PGSIZE);

    // Create a new thread to execute FILE_NAME. 
    char *saveptr, file_name_aux[strlen (file_name) + 1];
    char *file_name_cpy = file_name_aux;

    strlcpy (file_name_cpy, file_name, PGSIZE);
    file_name = strtok_r (file_name_cpy, " ", &saveptr);
    sema_and_exit *exit_status = (struct sema_and_exit* ) malloc 
                                 (sizeof (struct sema_and_exit));
    init_sema_and_exit (exit_status, file_name);
    list_push_back(&process_current ()->children_exit_status, exit_status->elem);
    tid = thread_create (file_name, PRI_DEFAULT, start_process, fn_copy);

    if (tid == TID_ERROR)
    {
        palloc_free_page (fn_copy);
        return TID_ERROR;
    }
    sema_down (&exit_status->sema_load);
    process *curr = process_current ();
    pid_with_elem *pid_elem = (pid_with_elem*) malloc (sizeof (pid_with_elem));
    init_pid_with_elem (pid_elem, tid);
    list_push_back (&curr->child_processes, &pid_elem->elem);     
    if (!exit_status->loaded_executable)
    {
        return -1;
    }
    return tid;
}

/* A thread function that loads a user process and starts it
   running. */

static void
start_process (void *file_name_)
{
    char *file_name = file_name_;
    struct intr_frame if_;
    bool success;
    char *token, *saveptr = NULL;
    int argc, argv_begin;

    // Initialize interrupt frame and load executable. /
    memset (&if_, 0, sizeof if_);
    if_.gs = if_.fs = if_.es = if_.ds = if_.ss = SEL_UDSEG;
    if_.cs = SEL_UCSEG;
    if_.eflags = FLAG_IF | FLAG_MBS;
    char *fn_copy_argc = malloc (sizeof(char) * (strlen(file_name) + 1)), 
         *fn_copy_argv = malloc (sizeof(char) * (strlen(file_name) + 1));

    char *file_name_cpy2 = (char *) 
                          malloc (sizeof (char) * (strlen (file_name) +1));
    strlcpy (file_name_cpy2, file_name, strlen (file_name) + 1);                        
    char *file_name_cpy = strtok_r (file_name_cpy2, " ", &saveptr);
    
    success = load (file_name_cpy, &if_.eip, &if_.esp);
    free (file_name_cpy2);
    process *curr = process_current ();

    struct list_elem *e = list_begin (&wait_semaphore_and_exit_status);
    struct list_elem *end = list_end (&wait_semaphore_and_exit_status);
    struct semaphore *sema_load = NULL;
    for (;e != end; e = list_next (e))
    {
       sema_and_exit *exit = list_entry (e, struct sema_and_exit, elem);
       if (exit->pid == curr->pid)
       {
           sema_load = &exit->sema_load;
           exit->loaded_executable = success;
           break;
       }     
    }
    ASSERT (sema_load != NULL);    
    sema_up (sema_load);
 
    if (!success) 
        thread_exit ();

    saveptr = NULL;
    strlcpy (fn_copy_argc, file_name, strlen (file_name) + 1);
    argc = 0;
    token = strtok_r (fn_copy_argc, " ", &saveptr);
    while (token != NULL)
    {
        argc++;
        token = strtok_r(NULL, " ", &saveptr);
    }
    free (fn_copy_argc);

    // Parsing the given arguments and adding each one of them onto the stack.
    uint32_t *argv[argc + 1]; 
    int i = 0;
    saveptr = NULL;
    strlcpy (fn_copy_argv, file_name, strlen (file_name) + 1);
    token = strtok_r (fn_copy_argv, " ", &saveptr);
    while (token != NULL)
    {
        if_.esp -= (strlen(token) + 1);
        memcpy (if_.esp, token, strlen(token) + 1);
        argv[i] = if_.esp;
        i++;
        token = strtok_r (NULL, " ", &saveptr);
    }
    free (fn_copy_argv);

    // Aligning the address correctly.
    while ((int) if_.esp % 4 != 0)
        if_.esp--;

    // Pushing the null pointer sentinel.
    if_.esp -= sizeof(int);
    char sentinel = '\0', *ptr = &sentinel;
    memcpy(if_.esp, ptr, sizeof(char));

    // Pushing addresses of argv in reverse order.
    for (int j = argc-1; j >= 0; j--) {
        if_.esp -= sizeof(int);
        memcpy(if_.esp, &argv[j], sizeof(int));
    }

    // Pushing the pointer to the first argument.
    argv_begin = (int) if_.esp;
    if_.esp -= sizeof(int);
    memcpy (if_.esp, &argv_begin, sizeof(int));

    // Pushing the number of arguments.
    if_.esp -= sizeof(int);
    memcpy (if_.esp, &argc, sizeof(int));

    // Pushing the fake return address.
    if_.esp -= 4;
    memcpy(if_.esp, ptr, sizeof (char));

    // If the stack size exceeds the limit, we quit and send an error message.
    if (PHYS_BASE - if_.esp > ARGS_LIMIT)
        PANIC ("ARGUMENTS TOO LONG");

    /* Start the user process by simulating a return from an
       interrupt, implemented by intr_exit (in
       threads/intr-stubs.S).  Because intr_exit takes all of its
       arguments on the stack in the form of a `struct intr_frame',
       we just point the stack pointer (%esp) to our stack frame
       and jump to it.*/
    asm volatile ("movl %0, %%esp; jmp intr_exit" : : "g" (&if_) : "memory");
    NOT_REACHED ();
}

/* Waits for thread TID to die and returns its exit status. 
 * If it was terminated by the kernel (i.e. killed due to an exception), 
 * returns -1.  
 * If TID is invalid or if it was not a child of the calling process, or if 
 * process_wait() has already been successfully called for the given TID, 
 * returns -1 immediately, without waiting.
 * 
 * This function will be implemented in task 2.
 * For now, it does nothing. */

int
process_wait (pid_t child_tid) 
{ 
    int result = -1;
    if (!is_direct_child (child_tid))
    {
        return result;
    }
    process *curr = process_current ();
    struct list_elem *e = list_begin (&curr->children_exit_handlers);
    struct list_elem *end = list_end (&curr->children_exit_handlers);
    struct semaphore *sema_wait = NULL;
    sema_and_exit *exit_status = NULL;
    for (; e != end; e = list_next (e))
    {
        exit_status = list_entry (e, sema_and_exit, elem);
        if (exit_status->pid == child_tid)
        {
            bool child_has_been_waited_on = exit_status->child_waited_on;
            if (child_has_been_waited_on) //redundant?
                return result;

            sema_wait = &exit_status->sema_wait;
            break;
        }    
    }
    ASSERT (sema_wait != NULL);
    if (sema_wait != NULL)//redundant?
    {
        sema_down (sema_wait);
        exit_status->child_waited_on = true;    
        result = exit_status->exit_status;
        exit_status->parent_done_with_sema = true;
        if (exit_status->child_done_with_sema)//redundant?
        {
            list_remove (exit_status->elem);
            free (exit_status);
        }
    }    
    return result;
}

/* Free the current process's resources. */

void
update_own_handler (void)
{
    process *curr = process_current ();
    lock_acquire (&curr->own_lock);
    struct list_elem *e = list_begin (&wait_semaphore_and_exit_status);
    struct list_elem *end = list_end (&wait_semaphore_and_exit_status);
    for (; e != end; e = list_next (e))
    {
        sema_and_exit *exit_handler = list_entry (e, sema_and_exit, elem);
        if (exit_handler->pid == curr->pid && 
                                      exit_handler->parent_done_with_sema )
        {
            list_remove (e);
            free (exit_handler);
            break;   
        }    
    }    
    lock_release (&curr->own_lock);
}  


void
update_children_handlers (void)
{
    process *curr = process_current ();
    lock_acquire (&curr->children_lock);
    struct list_elem *e = list_begin (&curr->children_exit_handlers);
    struct list_elem *end = list_end (&curr->children_exit_handlers);
    for (; e != end; e = list_remove (e))
    {
        sema_and_exit *exit = list_entry (e, sema_and_exit, elem);
        exit->parent_done_with_sema = true;
        if (exit->child_done_with_sema)
        {
            free (exit);
        }
    }
    lock_release (&curr->children_lock);
}  

void
process_exit (void)
{
    struct thread *cur = thread_current ();
    uint32_t *pd;
    /* Destroy the current process's page directory and switch back
     to the kernel-only page directory. */

    pd = cur->pagedir;
    if (pd != NULL) 
    {
      /* Correct ordering here is crucial.  We must set
         cur->pagedir to NULL before switching page directories,
         so that a timer interrupt can't switch back to the
         process page directory.  We must activate the base page
         directory before destroying the process's page
         directory, or our active page directory will be one
         that's been freed (and cleared). */

        cur->pagedir = NULL;
        pagedir_activate (NULL);
        pagedir_destroy (pd);
    }

    /* Doesn't need any synchronization because we don't modify the structure
       of the list and we also only read and write to a specific element to 
       which we know no other process is going to write to (except for the parent
       process, but that is synchronized with sema_wait). */



    process *curr = process_current ();
    curr->own_exit_handler->child_done_with_sema = true;
    curr->own_exit_handler->exit_status = curr->return_status;
    if (thread_current () == initial_thread) //term + free
    {
        update_children_handlers ();
        termination_message (exit_status->exit_status, curr->name);
        free_process (curr);
        return;
    }

    struct list_elem *e = list_begin (&curr->parent->children_exit_handlers);
    struct list_elem *end = list_end (&curr->parent->children_exit_handlers);
    for (; e != end; e = list_next (e))
    {
        sema_and_exit *exit_status = list_entry (e, sema_and_exit, elem);
        if (exit_status->pid == curr->pid)
        {
            termination_message (exit_status->exit_status, curr->name);
            update_children_handlers ();
            filesys_lock ();
            curr->executable->is_being_executed = false;
            file_close (curr->executable);
            filesys_unlock ();
            termination_message (exit_status->exit_status, curr->name);
            free_process (curr);
            sema_up (&exit_status->sema_wait);
            update_own_handler ();
            return;
        }    
    }
    ASSERT (false);
}

/* Sets up the CPU for running user code in the current
   thread.
   This function is called on every context switch. */

void
process_activate (void)
{
  struct thread *t = thread_current ();

  /* Activate thread's page tables. */
  pagedir_activate (t->pagedir);

  /* Set thread's kernel stack for use in processing
     interrupts. */
  tss_update ();
}

void
free_process (process *p)
{
    while (!list_empty (&p->child_processes))
    {
      struct list_elem *e = list_pop_front (&p->child_processes);
      free (list_entry (e, struct pid_with_elem, elem));
    }
    free (p->name);
    free (p);    
} 

void
termination_message (int exit_status, const char *name)
{
    printf ("%s: exit(%d)\n", name, exit_status);
}

void
init_pid_with_elem (pid_with_elem *pid_elem, pid_t pid)
{
    pid_elem->pid = pid; 
}    

/* We load ELF binaries.  The following definitions are taken
   from the ELF specification, [ELF1], more-or-less verbatim.  */

/* ELF types.  See [ELF1] 1-2. */
typedef uint32_t Elf32_Word, Elf32_Addr, Elf32_Off;
typedef uint16_t Elf32_Half;

/* For use with ELF types in printf(). */
#define PE32Wx PRIx32   /* Print Elf32_Word in hexadecimal. */
#define PE32Ax PRIx32   /* Print Elf32_Addr in hexadecimal. */
#define PE32Ox PRIx32   /* Print Elf32_Off in hexadecimal. */
#define PE32Hx PRIx16   /* Print Elf32_Half in hexadecimal. */

/* Executable header.  See [ELF1] 1-4 to 1-8.
   This appears at the very beginning of an ELF binary. */
struct Elf32_Ehdr
  {
    unsigned char e_ident[16];
    Elf32_Half    e_type;
    Elf32_Half    e_machine;
    Elf32_Word    e_version;
    Elf32_Addr    e_entry;
    Elf32_Off     e_phoff;
    Elf32_Off     e_shoff;
    Elf32_Word    e_flags;
    Elf32_Half    e_ehsize;
    Elf32_Half    e_phentsize;
    Elf32_Half    e_phnum;
    Elf32_Half    e_shentsize;
    Elf32_Half    e_shnum;
    Elf32_Half    e_shstrndx;
  };

/* Program header.  See [ELF1] 2-2 to 2-4.
   There are e_phnum of these, starting at file offset e_phoff
   (see [ELF1] 1-6). */
struct Elf32_Phdr
  {
    Elf32_Word p_type;
    Elf32_Off  p_offset;
    Elf32_Addr p_vaddr;
    Elf32_Addr p_paddr;
    Elf32_Word p_filesz;
    Elf32_Word p_memsz;
    Elf32_Word p_flags;
    Elf32_Word p_align;
  };

/* Values for p_type.  See [ELF1] 2-3. */
#define PT_NULL    0            /* Ignore. */
#define PT_LOAD    1            /* Loadable segment. */
#define PT_DYNAMIC 2            /* Dynamic linking info. */
#define PT_INTERP  3            /* Name of dynamic loader. */
#define PT_NOTE    4            /* Auxiliary info. */
#define PT_SHLIB   5            /* Reserved. */
#define PT_PHDR    6            /* Program header table. */
#define PT_STACK   0x6474e551   /* Stack segment. */

/* Flags for p_flags.  See [ELF3] 2-3 and 2-4. */
#define PF_X 1          /* Executable. */
#define PF_W 2          /* Writable. */
#define PF_R 4          /* Readable. */

static bool setup_stack (void **esp);
static bool validate_segment (const struct Elf32_Phdr *, struct file *);
static bool load_segment (struct file *file, off_t ofs, uint8_t *upage,
                          uint32_t read_bytes, uint32_t zero_bytes,
                          bool writable);

/* Loads an ELF executable from FILE_NAME into the current thread.
   Stores the executable's entry point into *EIP
   and its initial stack pointer into *ESP.
   Returns true if successful, false otherwise. */
bool
load (const char *file_name, void (**eip) (void), void **esp) 
{
  struct thread *t = thread_current ();
  struct Elf32_Ehdr ehdr;
  struct file *file = NULL;
  off_t file_ofs;
  bool success = false;
  int i;

  /* Allocate and activate page directory. */
  t->pagedir = pagedir_create ();
  if (t->pagedir == NULL) 
    goto done;
  process_activate ();

  /* Open executable file. */
  filesys_lock ();
  file = filesys_open (file_name);
  if (file == NULL) 
  {
      printf ("load: %s: open failed\n", file_name);
      goto done; 
  }
  file_deny_write (file);
  process_current ()->executable = file;  

  /* Read and verify executable header. */
  if (file_read (file, &ehdr, sizeof ehdr) != sizeof ehdr
      || memcmp (ehdr.e_ident, "\177ELF\1\1\1", 7)
      || ehdr.e_type != 2
      || ehdr.e_machine != 3
      || ehdr.e_version != 1
      || ehdr.e_phentsize != sizeof (struct Elf32_Phdr)
      || ehdr.e_phnum > 1024) 
    {
      printf ("load: %s: error loading executable\n", file_name);
      goto done; 
    }

  /* Read program headers. */
  file_ofs = ehdr.e_phoff;
  for (i = 0; i < ehdr.e_phnum; i++) 
    {
      struct Elf32_Phdr phdr;

      if (file_ofs < 0 || file_ofs > file_length (file))
        goto done;
      file_seek (file, file_ofs);

      if (file_read (file, &phdr, sizeof phdr) != sizeof phdr)
        goto done;
      file_ofs += sizeof phdr;
      switch (phdr.p_type) 
        {
        case PT_NULL:
        case PT_NOTE:
        case PT_PHDR:
        case PT_STACK:
        default:
          /* Ignore this segment. */
          break;
        case PT_DYNAMIC:
        case PT_INTERP:
        case PT_SHLIB:
          goto done;
        case PT_LOAD:
          if (validate_segment (&phdr, file)) 
            {
              bool writable = (phdr.p_flags & PF_W) != 0;
              uint32_t file_page = phdr.p_offset & ~PGMASK;
              uint32_t mem_page = phdr.p_vaddr & ~PGMASK;
              uint32_t page_offset = phdr.p_vaddr & PGMASK;
              uint32_t read_bytes, zero_bytes;
              if (phdr.p_filesz > 0)
                {
                  /* Normal segment.
                     Read initial part from disk and zero the rest. */
                  read_bytes = page_offset + phdr.p_filesz;
                  zero_bytes = (ROUND_UP (page_offset + phdr.p_memsz, PGSIZE)
                                - read_bytes);
                }
              else 
                {
                  /* Entirely zero.
                     Don't read anything from disk. */
                  read_bytes = 0;
                  zero_bytes = ROUND_UP (page_offset + phdr.p_memsz, PGSIZE);
                }
              if (!load_segment (file, file_page, (void *) mem_page,
                                 read_bytes, zero_bytes, writable))
                goto done;
            }
          else
            goto done;
          break;
        }
    }

  /* Set up stack. */
  if (!setup_stack (esp))
    goto done;

  /* Start address. */
  *eip = (void (*) (void)) ehdr.e_entry;

  success = true;

 done:
  /* We arrive here whether the load is successful or not. */
  if (file != NULL)
  {
      file->is_being_executed = true;
  }
  filesys_unlock ();
  return success;
}

/* load() helpers. */

static bool install_page (void *upage, void *kpage, bool writable);

/* Checks whether PHDR describes a valid, loadable segment in
   FILE and returns true if so, false otherwise. */
static bool
validate_segment (const struct Elf32_Phdr *phdr, struct file *file) 
{
  /* p_offset and p_vaddr must have the same page offset. */
  if ((phdr->p_offset & PGMASK) != (phdr->p_vaddr & PGMASK)) 
    return false; 

  /* p_offset must point within FILE. */
  if (phdr->p_offset > (Elf32_Off) file_length (file)) 
    return false;

  /* p_memsz must be at least as big as p_filesz. */
  if (phdr->p_memsz < phdr->p_filesz) 
    return false; 

  /* The segment must not be empty. */
  if (phdr->p_memsz == 0)
    return false;
  
  /* The virtual memory region must both start and end within the
     user address space range. */
  if (!is_user_vaddr ((void *) phdr->p_vaddr))
    return false;
  if (!is_user_vaddr ((void *) (phdr->p_vaddr + phdr->p_memsz)))
    return false;

  /* The region cannot "wrap around" across the kernel virtual
     address space. */
  if (phdr->p_vaddr + phdr->p_memsz < phdr->p_vaddr)
    return false;

  /* Disallow mapping page 0.
     Not only is it a bad idea to map page 0, but if we allowed
     it then user code that passed a null pointer to system calls
     could quite likely panic the kernel by way of null pointer
     assertions in memcpy(), etc. */
  if (phdr->p_vaddr < PGSIZE)
    return false;

  /* It's okay. */
  return true;
}

/* Loads a segment starting at offset OFS in FILE at address
   UPAGE.  In total, READ_BYTES + ZERO_BYTES bytes of virtual
   memory are initialized, as follows:

        - READ_BYTES bytes at UPAGE must be read from FILE
          starting at offset OFS.

        - ZERO_BYTES bytes at UPAGE + READ_BYTES must be zeroed.

   The pages initialized by this function must be writable by the
   user process if WRITABLE is true, read-only otherwise.

   Return true if successful, false if a memory allocation error
   or disk read error occurs. */
static bool
load_segment (struct file *file, off_t ofs, uint8_t *upage,
              uint32_t read_bytes, uint32_t zero_bytes, bool writable) 
{
  ASSERT ((read_bytes + zero_bytes) % PGSIZE == 0);
  ASSERT (pg_ofs (upage) == 0);
  ASSERT (ofs % PGSIZE == 0);

  file_seek (file, ofs);
  while (read_bytes > 0 || zero_bytes > 0) 
    {
      /* Calculate how to fill this page.
         We will read PAGE_READ_BYTES bytes from FILE
         and zero the final PAGE_ZERO_BYTES bytes. */
      size_t page_read_bytes = read_bytes < PGSIZE ? read_bytes : PGSIZE;
      size_t page_zero_bytes = PGSIZE - page_read_bytes;
      
      /* Check if virtual page already allocated */
      struct thread *t = thread_current ();
      uint8_t *kpage = pagedir_get_page (t->pagedir, upage);
      
      if (kpage == NULL){
        
        /* Get a new page of memory. */
        kpage = palloc_get_page (PAL_USER);
        if (kpage == NULL){
          return false;
        }
        
        /* Add the page to the process's address space. */
        if (!install_page (upage, kpage, writable)) 
        {
          palloc_free_page (kpage);
          return false; 
        }        
      }

      /* Load data into the page. */
      if (file_read (file, kpage, page_read_bytes) != (int) page_read_bytes)
        {
          palloc_free_page (kpage);
          return false; 
        }
      memset (kpage + page_read_bytes, 0, page_zero_bytes);

      /* Advance. */
      read_bytes -= page_read_bytes;
      zero_bytes -= page_zero_bytes;
      upage += PGSIZE;
    }
  return true;
}

/* Create a minimal stack by mapping a zeroed page at the top of
   user virtual memory. */
static bool
setup_stack (void **esp) 
{
  uint8_t *kpage;
  bool success = false;

  kpage = palloc_get_page (PAL_USER | PAL_ZERO);
  if (kpage != NULL) 
    {
      success = install_page (((uint8_t *) PHYS_BASE) - PGSIZE, kpage, true);
      if (success)
        *esp = PHYS_BASE;
      else
        palloc_free_page (kpage);
    }

  return success;
}

/* Adds a mapping from user virtual address UPAGE to kernel
   virtual address KPAGE to the page table.
   If WRITABLE is true, the user process may modify the page;
   otherwise, it is read-only.
   UPAGE must not already be mapped.
   KPAGE should probably be a page obtained from the user pool
   with palloc_get_page().
   Returns true on success, false if UPAGE is already mapped or
   if memory allocation fails. */
static bool
install_page (void *upage, void *kpage, bool writable)
{
  struct thread *t = thread_current ();

  /* Verify that there's not already a page at that virtual
     address, then map our page there. */
  return (pagedir_get_page (t->pagedir, upage) == NULL
          && pagedir_set_page (t->pagedir, upage, kpage, writable));
}

process*
process_current (void)
{
    return thread_current ()->process;      
}

process*
get_process_from_tid (tid_t tid)
{
    process *result = NULL;
    enum intr_level old_level = intr_disable ();
    struct list_elem *e = list_begin (&all_list);
    struct list_elem *end = list_end (&all_list);
    for (;e != end; e = list_next (e))
    {
        struct thread *t = list_entry (e, struct thread, allelem);
        if (t->tid == tid)
        {
            result = t->process;
            break;
        }    
    }    
    intr_set_level (old_level); 
    return result;
}    

#define MAX_NAME_LENGTH 16

/* Not finished */
void
init_process (process **p, pid_t pid)
{
    *p = (struct process* ) malloc (sizeof (struct process));
    struct thread *t = get_thread_from_tid (pid);
    (*p)->own_exit_handler =
    (*p)->pid = pid;
    (*p)->name = (char* ) malloc (sizeof (MAX_NAME_LENGTH));
    strlcpy ((*p)->name, t->name, strlen (t->name) + 1);
    (*p)-> next_fd_id = 2; //0 and 1 are reserved for STDIN and STDOUT
    (*p)->return_status = 0;
    list_init (&(*p)->children_exit_handlers);
    (*p)->loaded_executable = false;
    (*p)->parent = NULL;
    struct thread *curr = thread_current ();
    lock_init (&(*p)->mutex);
    if (list_size (&all_list))
    {
        (*p)->parent = curr->process;
        (*p)->own_exit_handler = search_in_parent_exits ((*p)->parent,pid);
        ASSERT ((*p)->own_exit_handler != NULL);
    }
//    list_push_back (&(process_current ()->child_processes), &(*p)->elem);

    (*p)->is_waited_on = false; 
//    sema_init(&((*p)->sem_wait), 0);
    (*p)->executable = NULL;
}

void
init_sema_and_exit (sema_and_exit *exit_status, const char *name)
{
    exit_status->pid = allocate_tid ();
    exit_status->exit_status = 0;
    sema_init (&exit_status->sema_wait, 0);
    sema_init (&exit_status->sema_load, 0);
    exit_status->parent_done_with_sema = false;
    exit_status->child_done_with_sema = false;     
    exit_status->child_waited_on = false;
    exit_status->loaded_executable = false;
    exit_status->name = (char*) malloc (sizeof (char) * (strlen (name) + 1));
    strlcpy (exit_status->name, name, strlen (name) + 1);
}

sema_and_exit*
search_in_parent_exits (process *parent, pid_t pid)
{
   struct list *children_handlers = &parent->children_exit_handlers;
   struct list *e = list_begin (children_handlers);
   struct list *end = list_end (children_handlers);
   for (;e != end; e = list_next (e))
   {
       sema_and_exit *exit = list_entry (e, sema_and_exit, elem);
       if (exit->pid == pid)
       {
           return exit;
       }
   }
    return NULL;
}

bool 
is_direct_child (pid_t child_tid)
{
    process *curr = process_current ();
    struct list_elem *e = list_begin (&curr->children_exit_handlers);
    struct list_elem *end = list_end (&curr->children_exit_handlers);
    for (;e != end; e = list_next (e)) 
    {
        sema_and_exit *exit_handler = list_entry (e, struct sema_and_exit, elem);
        if (exit_handler->pid == child_tid)
        {     
            return true;
        }  
    }
    return false;
}

struct thread*
get_thread_from_tid (pid_t pid)
{
    enum intr_level old_level = intr_disable ();
    struct list_elem *e = list_begin (&all_list);
    struct list_elem *end = list_end (&all_list);
    struct thread *t = NULL;
    for (; e != end; e = list_next (e))
    {
        t = list_entry (e, struct thread, allelem);
        if (t->tid == pid) 
        {
            break;
        }    
    }    
    intr_set_level (old_level);
    return t;
}  
