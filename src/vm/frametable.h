#ifndef PINTOS_21TASK3_FRAMETABLE_H
#define PINTOS_21TASK3_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"

struct hash frame_table;
struct lock frame_table_lock;

struct frame_entry {
    void *frame_addr;
    void *page;
    struct thread *owner;
    struct hash_elem hash_elem;
};

void init_frame_table(void);
void *frame_allocate(void *page, struct thread *owner);
struct frame_entry *frame_lookup(void *page);
void frame_free(void *frame);
void destroy_frame_table(void);
struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);

#endif // PINTOS_21TASK3_FRAMETABLE_H
