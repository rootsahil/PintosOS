//
// Created by sahil on 05/11/2024.
//

#ifndef CHILD_PARENT_MAP_H
#define CHILD_PARENT_MAP_H

#include "threads/thread.h"
#include "lib/kernel/hash.h"

struct child_parent_entry {

    tid_t child_id;
    tid_t parent_id;
    struct hash_elem hash_elem;

};

void child_parent_map_init(void);

void child_parent_map_insert(tid_t child_id, tid_t parent_id);

tid_t child_parent_map_find(tid_t child_id);

void child_parent_map_delete(tid_t child_id);

//destroys whole hash table
void child_parent_map_destroy(void);

#endif //CHILD_PARENT_MAP_H
