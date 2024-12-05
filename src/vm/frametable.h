#ifndef PINTOS_21TASK3_FRAMETABLE_H
#define PINTOS_21TASK3_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"


struct thread_upage_pair {
    struct thread *thread;
    void *upage; 
    struct list_elem thread_upage_elem; 
};

struct frame_entry {
    void *frame_addr;      // Physical address of the frame
    void *upage;            // User Virtual address mapped to the frame
    void *kpage;              // Kernel Virtual Address corresponding to the frame
    struct list owners;      //list of owners
    struct list thread_upage_pairs; // list of (thread, upage) pairs 
    struct hash_elem hash_elem; // Hash element for frame table
    struct list_elem list_elem; // List element for recency list
    bool is_accessed;           // True if frame has been accessed recently
};

void frame_table_init(void);
void *frame_allocate(void *upage, struct thread *owner);
void destroy_frame_table(void);
void frame_free(void *kpage);
struct frame_entry *frame_lookup(void *kpage);
void *frame_evict(void);



#endif // PINTOS_21TASK3_FRAMETABLE_H
