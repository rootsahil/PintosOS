#ifndef USERPROG_PROCESS_H
#define USERPROG_PROCESS_H
#define USERPROG
#include "threads/thread.h"

tid_t process_execute (const char *file_name);
int process_wait (tid_t);
void process_exit (void);
void process_activate (void);

struct wait_relationship {
    tid_t parent_tid;
    tid_t child_tid;
    int child_exit_status; 
    bool child_is_loaded; 

};
#endif /* userprog/process.h */
