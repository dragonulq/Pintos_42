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
#include "vm/frame.h"
#include "vm/page.h"


#define ARGS_LIMIT 4096

static thread_func start_process NO_RETURN;
static bool load (const char *cmdline, void (**eip) (void), void **esp);
//process* get_process_from_tid (tid_t tid);
static struct thread* get_thread_from_tid (tid_t tid);
bool is_valid_wait (pid_t child_tid);
void termination_message (int exit_status, const char *name);
int update_own_handler (void);
void update_children_handlers (void);
static size_t get_position (struct list *f_infos);

/* Starts a new thread running a user program loaded from
   FILENAME.  The new thread may be scheduled (and may even exit)
   before process_execute() returns.  Returns the new process's
   thread id, or TID_ERROR if the thread cannot be created. */

tid_t
process_execute (const char *file_name)
{
    process *curr = process_current ();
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
    sema_and_exit *exit = (struct sema_and_exit* ) malloc
                                 (sizeof (struct sema_and_exit));

    if (exit == NULL)
    {
        thread_current ()->process->return_status = -1;
        thread_exit();
    }

    init_sema_and_exit (exit);
    lock_acquire (curr->children_lock);
    list_push_back (process_current ()->children_exit_handlers, &exit->elem);
    lock_release (curr->children_lock);
    curr->curr_child_id = exit->pid;
    tid = thread_create (file_name, PRI_DEFAULT, start_process, fn_copy);

    if (tid == TID_ERROR)
    {
        palloc_free_page (fn_copy);
        return TID_ERROR;
    }
    sema_down (&exit->sema_load);
    if (!exit->loaded_executable)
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
    process *curr = process_current ();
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

    if (fn_copy_argc == NULL || fn_copy_argv == NULL)
    {
        thread_current ()->process->return_status = -1;
        thread_exit();
    }

    char *file_name_cpy2 = (char *)
                          malloc (sizeof (char) * (strlen (file_name) +1));
    if (file_name_cpy2 == NULL)
    {
        thread_current ()->process->return_status = -1;
        thread_exit();
    }

    strlcpy (file_name_cpy2, file_name, strlen (file_name) + 1);
    char *file_name_cpy = strtok_r (file_name_cpy2, " ", &saveptr);

    success = load (file_name_cpy, &if_.eip, &if_.esp);
    free (file_name_cpy2);

    lock_acquire (curr->own_lock);
    struct list_elem *e = list_begin (curr->parent_list);
    struct list_elem *end = list_end (curr->parent_list);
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
    lock_release (curr->own_lock);
    ASSERT (sema_load != NULL);
    sema_up (sema_load);

    if (!success)
    {
        palloc_free_page (file_name);
        thread_current ()->process->return_status = -1;
        thread_exit ();
    }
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
    palloc_free_page (file_name);

    // If the stack size exceeds the limit, we quit and send an error message.
    if (PHYS_BASE - if_.esp > ARGS_LIMIT)
    {
        thread_current()->process->return_status = -1;
        thread_exit();
    }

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
    process *curr = process_current ();
    int result = -1;
    lock_acquire (curr->children_lock);
    if (!is_valid_wait (child_tid))
    {
        lock_release (curr->children_lock);
        return result;
    }
    struct list_elem *e = list_begin (curr->children_exit_handlers);
    struct list_elem *end = list_end (curr->children_exit_handlers);
    sema_and_exit *exit = NULL;
    for (; e != end ; e = list_next (e))
    {
        exit = list_entry (e, sema_and_exit, elem);
        if (exit->pid == child_tid)
        {
            break;
        }
        exit = NULL;
    }
    lock_release (curr->children_lock);
    ASSERT (exit != NULL);
    sema_down (&exit->sema_wait);
    lock_acquire (curr->children_lock);
    exit->parent_done_with_sema = true;
    result = exit->exit_status;
    if (exit->child_done_with_sema)
    {
        list_remove (&exit->elem);
        free (exit);
    }
    lock_release (curr->children_lock);
    return result;
}

/* Free the current process's resources. */
#define UNUSED_ERROR_CODE -100

int
update_own_handler (void)
{
    process *curr = process_current ();
    int result = UNUSED_ERROR_CODE;
    lock_acquire (curr->own_lock);
    struct list_elem *e = list_begin (curr->parent_list);
    struct list_elem *end = list_end (curr->parent_list);
    while (e != end)
    {
        sema_and_exit *exit = list_entry (e, sema_and_exit, elem);
        if (exit->pid == curr->pid)
        {
            exit->child_done_with_sema = true;
            exit->exit_status = curr->return_status;
            result = exit->exit_status;
            if (exit->parent_done_with_sema)
            {
                list_remove (e);
                if (exit->parent_exited)
                {
                    free (exit);
                    if (list_empty (curr->parent_list))
                    {
                        free (curr->parent_list);
                        free (curr->own_lock);
                    }
                    return result;
                }
            }
            else
            {
                sema_up (&exit->sema_wait);
            }
            break;
        }
        e = list_next (e);
    }
    lock_release (curr->own_lock);
    ASSERT (result != UNUSED_ERROR_CODE);
    return result;
}


void
update_children_handlers (void)
{
    process *curr = process_current ();
    lock_acquire (curr->children_lock);
    struct list_elem *e = list_begin (curr->children_exit_handlers);
    struct list_elem *end = list_end (curr->children_exit_handlers);
    while (e != end)
    {
        sema_and_exit *exit = list_entry (e, sema_and_exit, elem);
        exit->parent_done_with_sema = true;
        exit->parent_exited = true;
        if (exit->child_done_with_sema)
        {
            e = list_remove (e);
            free (exit);
        }
        else
        {
            e = list_next (e);
        }
    }
    if (list_empty (curr->children_exit_handlers))
    {
        free (curr->children_exit_handlers);
        free (curr->children_lock);
        return;
    }
    lock_release (curr->children_lock);
}

void
process_exit (void)
{
      struct thread *cur = thread_current ();
      uint32_t *pd;
      /* Destroy the current process's page directory and switch back
       to the kernel-only page directory. */
      process *curr = process_current ();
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

      file *executable = curr->executable;
      update_children_handlers ();
      int exit_status = UNUSED_ERROR_CODE;
      char *name = curr->name;
      if (cur != initial_thread)
      {
          exit_status = update_own_handler ();
      }
      else
      {
          free_process (curr);
      }
      termination_message (exit_status, name);
      filesys_lock ();
      if (executable != NULL)
      {
          executable->is_being_executed = false;//SHould this be done at the end of thread_exit()?
          file_close (executable);
      }
      filesys_unlock ();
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
    free (p->name);
    free (p);
}

void
termination_message (int exit_status, const char *name)
{
    printf ("%s: exit(%d)\n", name, exit_status);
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
              uint32_t read_bytes, uint32_t zero_bytes, bool writable) {
    ASSERT((read_bytes + zero_bytes) % PGSIZE == 0);
    ASSERT(pg_ofs(upage) == 0);
    ASSERT(ofs % PGSIZE == 0);

    file_seek(file, ofs);
    bool first_iter = true;
    void *old_upage = upage;
    while (read_bytes > 0 || zero_bytes > 0) {
        /* Calculate how to fill this page.
           We will read PAGE_READ_BYTES bytes from FILE
           and zero the final PAGE_ZERO_BYTES bytes. */


        /* Check if virtual page already allocated */
        struct thread *t = thread_current();
        //uint8_t *kpage = pagedir_get_page (t->pagedir, upage);
        void *kpage;
        if (((void *) upage) == pg_round_down ((void *) upage))
        {
            *kpage = pagedir_get_page(t->pagedir, upage);
        }
        struct page *new_pg = NULL;
        if (first_iter || (((void*) upage) - old_upage) >= PGSIZE)
        {
            if(!first_iter)
            {
                old_upage += PGSIZE;
            }
            if (kpage == NULL) {
                // kpage = allocate_page(upage, false, ZERO);
                new_pg = allocate_page(upage, writable, ZERO);

                /* Get a new page of memory. */
                //kpage = get_frame (PAL_USER);
                if (/*kpage*/ new_pg == NULL) {
                    return false;
                }

                /* Add the page to the process's address space.
                if (!install_page (upage, kpage, writable))
                {
                  free_frame (kpage);
                  return false;
                }*/
            }
            else
                {
                    new_pg = find_page_sup_table(pg_round_down(upage));
                }
        }
	ASSERT (new_pg != NULL);
	size_t pos = get_position (&new_pg->f_infos);
	size_t page_read_bytes = (pos + read_bytes) < PGSIZE ? (pos + read_bytes) : (PGSIZE - pos);
	size_t page_zero_bytes = (PGSIZE - page_read_bytes - pos) <= zero_bytes ?
	                            (PGSIZE - page_read_bytes - pos) : zero_bytes;
	struct list *f_infos = &new_pg->f_infos;
	file_info *f_info = malloc (sizeof (file_info)); //check..
        file_info_init (f_info, file, ofs, page_read_bytes, page_zero_bytes, pos, upage);
        list_push_back (f_infos, &f_info->f_elem);

            /* Load data into the page. */
            /*if (file_read (file, kpage, page_read_bytes) != (int) page_read_bytes)
              {
                free_frame (kpage);
                return false;
              }
            memset (kpage + page_read_bytes, 0, page_zero_bytes);*/

            /* Advance. */
            read_bytes -= page_read_bytes;
            zero_bytes -= page_zero_bytes;
            upage += page_read_bytes + page_zero_bytes;
            first_iter = false;
        }
    return true;
}

/* Create a minimal stack by mapping a zeroed page at the top of
   user virtual memory. */
static bool
setup_stack (void **esp)
{
  //uint8_t *kpage;
  void *kpage;
  bool success = false;

  kpage = get_frame (PAL_USER | PAL_ZERO);
  if (kpage != NULL)
    {
      success = install_page (((uint8_t *) PHYS_BASE) - PGSIZE, kpage, true);
      if (success)
        *esp = PHYS_BASE;
      else
        free_frame (kpage);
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

/*process*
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
} */

#define MAX_NAME_LENGTH 16


void
init_process (process **p, pid_t pid)
{
    process *curr = process_current ();
    *p = (struct process* ) malloc (sizeof (struct process));
    if (p == NULL)
    {
        thread_current()->process->return_status = -1;
        thread_exit();
    }

    struct thread *t = get_thread_from_tid (pid);
    (*p)->pid = pid;
    (*p)->name = (char* ) malloc (sizeof (MAX_NAME_LENGTH));
    if ((*p)->name == NULL)
    {
        thread_current()->process->return_status = -1;
        thread_exit();
    }

    strlcpy ((*p)->name, t->name, strlen (t->name) + 1);
    (*p)-> next_fd_id = 2; //0 and 1 are reserved for STDIN and STDOUT
    (*p)->return_status = 0;
    (*p)->parent = NULL;
    (*p)->parent_list = curr->children_exit_handlers;
    (*p)->own_lock = curr->children_lock;
    (*p)->children_lock = (struct lock*) malloc (sizeof (struct lock));
    if ((*p)->children_lock == NULL)
    {
        thread_current()->process->return_status = -1;
        thread_exit();
    }
    (*p)->children_exit_handlers = (struct list*) malloc (sizeof(struct list));
    if ((*p)->children_exit_handlers == NULL)
    {
        thread_current()->process->return_status = -1;
        thread_exit();
    }
    list_init ((*p)->children_exit_handlers);
    ASSERT ((*p)->children_exit_handlers != NULL);
    ASSERT ((*p)->children_lock != NULL);
    lock_init ((*p)->children_lock);
    list_init ((*p)->children_exit_handlers);
    (*p)->parent = thread_current ()->process;
    (*p)->executable = NULL;
}

void
init_sema_and_exit (sema_and_exit *exit_status)
{
    exit_status->pid = allocate_tid ();
    exit_status->exit_status = 0;
    sema_init (&exit_status->sema_wait, 0);
    sema_init (&exit_status->sema_load, 0);
    exit_status->parent_done_with_sema = false;
    exit_status->child_done_with_sema = false;
    exit_status->loaded_executable = false;
}

bool
is_valid_wait (pid_t child_tid)
{
    process *curr = process_current ();
    struct list_elem *e = list_begin (curr->children_exit_handlers);
    struct list_elem *end = list_end (curr->children_exit_handlers);
    for (;e != end; e = list_next (e))
    {
        sema_and_exit *exit = list_entry (e, struct sema_and_exit, elem);
        if (exit->pid == child_tid && !exit->parent_done_with_sema)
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

/*This should be a small list*/
static size_t
get_position (struct list *f_infos)
{
    size_t result = 0;
    struct list_elem *e = list_begin (f_infos);
    struct list_elem *end = list_end (f_infos);
    for (; e != end; e = list_next (e))
    {
            file_info *f = list_entry (e, file_info, f_elem);
            result += f->read_bytes;
            result += f->zero_bytes;
    }
    return result;
}	











