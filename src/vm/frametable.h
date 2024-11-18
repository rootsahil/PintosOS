#ifndef VM_FRAMETABLE_H
#define VM_FRAMETABLE_H

#include <stdbool.h>
#include "threads/thread.h"
#include "lib/kernel/hash.h"

//okay ill comment my code now, because im scared i might forget since i wrote it in one sitting : ( scolliosis inbound. note to self: touch grass

/*

this is the frame entry in our frame table, 
it has the frame address (this is the address returned when we use pallog to get a page from the uesr pool), 
a page, 
a thread that owns the entry (this is useful for when we want to delete entries when a thread / process exits),  
and then the hash elem which links it to the wider hash table - oops

*/ 
struct frame_entry {

    void *frame_addr; 
    void *page;
    struct thread *owner; 
    struct hash_elem hash_elem; 

}

void frametable_init(void);
void *frame_allocate(void *page);
void *frame_evict(void); 
void free_frame_by_addr(void *frame_addr); 
void destroy_frame_table(void);

//clock functions
void resize_clock(void);

#endif 