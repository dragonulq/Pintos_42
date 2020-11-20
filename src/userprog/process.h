#ifndef USERPROG_PROCESS_H
#define USERPROG_PROCESS_H
#include <stdbool.h>
#include <list.h>
#include "threads/synch.h"

typedef int pid_t;

/*struct exit_status {
    int exit_status;
    pid_t pid;
    struct list_elem elem;
};*/  

typedef struct process
{
    pid_t pid;
    char *name;
    //struct thread *thread;
    int next_fd_id;
    int return_status;
    struct list child_processes;
    struct list_elem elem;
    struct process *parent;
    bool loaded_executable;
    struct semaphore sema_load;
    bool is_waited_on;
    struct semaphore sem_wait;
    struct list child_exit_status; 
}process;

typedef struct sema_and_exit {
    pid_t pid;
    int exit_status;
    char *name;
    struct list_elem elem;
    struct semaphore sema_wait;
    bool parent_done_with_sema;
    bool child_done_with_sema; 
    bool child_waited_on;
    bool loaded_executable;
}sema_and_exit;  

typedef struct pid_with_elem {
    pid_t pid;
    struct list_elem elem;
}pid_with_elem;  


void init_process (process **process, pid_t tid);
pid_t process_execute (const char *file_name);
int process_wait (pid_t tid);
void process_exit (void);
void process_activate (void);
process* process_current (void); 
process* get_process_from_tid (pid_t pid);
void init_sema_and_exit (sema_and_exit *exit_status, const char *name);
void free_process (process *process);

#endif /* userprog/process.h */
