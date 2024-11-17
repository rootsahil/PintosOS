#ifndef VM_FRAMETABLE_H
#define VM_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"

struct frame_entry {

    void *frame_addr; 
    void *page;
    struct thread *owner; 
    bool accessed;                  //used for eviction policy
    bool dirty;
    struct hash_elem hash_elem; 

}

void frametable_init(void);
void *frame_allocate(void *page);
void frame_free(void *frame_addr);
void *frame_evict(void); 


#endif 