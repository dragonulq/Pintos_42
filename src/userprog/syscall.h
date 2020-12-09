#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

void syscall_init (void);
void filesys_lock (void);
void filesys_unlock (void);

void check_ptr (const void* vaddr);
void check_str (const void *str);
void check_buffer (const void* buffer, unsigned size);
void check_page_ptr (const void *vaddr);
int get_page_ptr (const void *vaddr);

#endif /* userprog/syscall.h */


