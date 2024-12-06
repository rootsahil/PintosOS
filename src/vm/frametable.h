#ifndef PINTOS_21TASK3_FRAMETABLE_H
#define PINTOS_21TASK3_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"


struct owner_entry { //entry for owner_list
    struct thread *owner;
    void *upage;
    struct list_elem list_elem;
};
struct frame_entry {
    void *kpage;                // Kernel Virtual Address corresponding to the frame
    void *upage;                // User Virtual Address corresponding to the frame
    struct thread *owner;       // First owner 
    bool is_pinned;             // True if the frame is pinned
    bool is_accessed;          // True if the frame has been accessed recently 
    struct hash_elem hash_elem; // Hash element for frame table
    struct list_elem list_elem; // List element for recency list
    struct list owner_list;     // List of owners

};

void frame_table_init(void);                             //initialises frame table, its lock, recency list, and sets clock hand to NULL
void *frame_allocate(void *upage, struct thread *owner); //allocates frame, and inserts entry for it into frame table
void *frame_allocate_pinned();                           //allocates pinned frame, which cant be removed by eviction
void destroy_frame_table(void);                          //destroys the frame table
void frame_free(void *kpage);                            //frees given frame, and removes its entry from frame table
struct frame_entry *frame_lookup(void *kpage);           //returns frame entry for given frame, or NULL if not in table
void frame_evict(void);                                  //evicts a frame

#endif // PINTOS_21TASK3_FRAMETABLE_H