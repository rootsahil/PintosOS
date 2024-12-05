#ifndef PINTOS_21TASK3_FRAMETABLE_H
#define PINTOS_21TASK3_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"


struct owner_entry {
    struct thread *owner;
    void *upage;
    struct list_elem list_elem;
};
struct frame_entry {
    void *kpage;              // Kernel Virtual Address corresponding to the frame
    void *upage;              // User Virtual Address corresponding to the frame
    struct thread *owner;
    bool is_pinned;           // True if the frame is pinned
    struct hash_elem hash_elem; // Hash element for frame table
    struct list_elem list_elem; // List element for recency list

    struct list owner_list;

};

void frame_table_init(void);
void *frame_allocate(void *upage, struct thread *owner);
void *frame_allocate_pinned();
void destroy_frame_table(void);
void frame_free(void *kpage);
struct frame_entry *frame_lookup(void *kpage);
void *frame_evict(void);



#endif // PINTOS_21TASK3_FRAMETABLE_H
