//
// Created by sahil on 05/11/2024.
//

#ifndef CHILD_PARENT_MAP_H
#define CHILD_PARENT_MAP_H

typedef int tid_t;
#include "lib/kernel/hash.h"
#include "threads/synch.h"



/*
    Contains parent-child relationship. 
    Parent can have multiple childs.
    Childs can only have 1 parent.
*/
struct child_parent_entry {
    tid_t child_id;
    tid_t parent_id;
    int child_exit_status; 
    bool child_has_exited;
    bool child_has_loaded; 
    bool child_is_terminated_by_kernel; 
    bool child_has_waited;
    struct semaphore wait_sema;
    struct semaphore load_sema;
    struct hash_elem hash_elem;
};

void child_parent_map_init(void);

void child_parent_map_insert(tid_t child_id, tid_t parent_id);

struct child_parent_entry* child_parent_map_find(tid_t child_id);

void child_parent_map_delete(tid_t child_id);

void parent_tidy(tid_t parent_id);

//destroys whole hash table
void child_parent_map_destroy(void);

#endif //CHILD_PARENT_MAP_H
