//
// Created by sahil on 05/11/2024.
//

#ifndef TID_THREAD_MAP_H
#define TID_THREAD_MAP_H

#include "threads/thread.h"
#include "lib/kernel/hash.h"

struct tid_thread_entry {

    tid_t tid;
    struct thread *t;
    struct hash_elem hash_elem;

};

void tid_thread_map_init(void);

//inserts tid thread pair into hash table
void tid_thread_map_insert(tid_t tid, struct thread *t);

struct thread *tid_thread_map_find(tid_t tid);

void tid_thread_map_delete(tid_t tid);

void tid_thread_map_destroy(void);

#endif //TID_THREAD_MAP_H
