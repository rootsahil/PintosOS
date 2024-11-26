#ifndef PINTOS_21TASK3_FRAMETABLE_H
#define PINTOS_21TASK3_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"

static struct hash frame_table;
static struct lock frame_table_lock;

struct frame_entry {
    void *frame_addr;      // Physical address of the frame
    void *page;            // Virtual address mapped to the frame
    struct thread *owner;
    struct hash_elem hash_elem; // Hash element for frame table
    struct list_elem list_elem; // List element for recency list
};

void init_frame_table(void);
void *frame_allocate(void *page, struct thread *owner);
void destroy_frame_table(void);

static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
static void *frame_evict(void);
struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);
static struct frame_entry *select_victim_frame(void);
struct frame_entry *frame_lookup(void *frame_addr);

#endif // PINTOS_21TASK3_FRAMETABLE_H
