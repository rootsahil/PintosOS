#include "vm/frame.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "userprog/pagedir.h"
#include "devices/timer.h"
#include "lib/kernel/hash.h"
#include "devices/swap.h"
#include "vm/supp_page_table.h"

#define INITIAL_CAPACITY 1024

struct hash frame_table;

/*
 things to improve:
 - resizing clock array (done)
 - optimising critical section
 - write a function to write back to the storage system we use
 - havent handled aliasing
 */


/*
clock: this is an array of pointers that point to all the frames we have, think of a clock and the clock hand points to a frame, and then the next... this is how the clock replacement algorithm works
which is the eviciton policy i decided to implement
points of discussion: instead of hard coding its size, should we make it resiable (also should we use any other data structure since its quite inefficent to traverse... foreshadowing oops)
frame_no: tells us how many frames we have on our clock
clock_hand: points to 0, and then moves around the clock (through the frames)
*/
struct frame_entry **clock; 
size_t frame_no = 0;
size_t clock_hand = 0;
size_t clock_capacity = 0;

#define INITIAL_CAPACITY 1024

unsigned frame_hash(struct hash_elem *e, void *aux UNUSED) {
   
    struct frame_entry *entry = hash_entry(e, struct frame_entry, hash_elem);
    void *frame_addr = &(entry->frame_addr);  
    size_t size = sizeof(entry->frame_addr);   

    return hash_bytes(frame_addr, size);      
}

bool frame_less(struct hash_elem *a, struct hash_elem *b, void *aux UNUSED) {

    struct frame_entry *entry_a = hash_entry(a, struct frame_entry, hash_elem);
    struct frame_entry *entry_b = hash_entry(b, struct frame_entry, hash_elem);

    void *a_addr = entry_a->frame_addr;
    void *b_addr = entry_b -> frame_addr;

    return a_addr < b_addr; 

}

void frametable_init(void) {
    hash_init(&frame_table, frame_hash, frame_less, NULL);

    clock = malloc(INITIAL_CAPACITY * sizeof(struct frame_entry *));
    if (clock == NULL) {
        PANIC("failed to allocate memory for clock ");
    }
    clock_capacity = INITIAL_CAPACITY;
}

/*
 quetion: do we disable interrupts?
 */
void *frame_allocate(void *page) {

    void *frame = palloc_get_page(PAL_USER);

    if (frame == NULL) {

        frame = frame_evict(); //TODO: define this later on - ive defined this now using the clock eviction policy

        if (frame == NULL) {
            PANIC("oh no! out of memory :( when trying to evict");
        }
    }

    struct frame_entry *entry = malloc(sizeof(struct frame_entry));

    if (entry == NULL) {
        PANIC("out of memory :( when allocating frame entry");
    }

    entry->frame_addr = frame;
    entry->page = page;
    entry->owner = thread_current();

    hash_insert(&frame_table, &entry->hash_elem);

    if (frame_no >= clock_capacity) {
        resize_clock();
    }

    clock[frame_no] = entry;
    frame_no++;

    if (!pagedir_set_page(thread_current()->pagedir, page, frame, true)) {
        free_frame_by_addr(frame);
        free(entry);
        PANIC("Failed to map virtual address to physical frame");
    }

    return frame;

}

void *frame_evict(void) {

    if (frame_no == 0) {
        return NULL; 
    }

    /*
    I'm meant to disable interrupts right? since im using threads, and race conditions?? 
    i dont think its efficient since of my loop, we want critical section to be short but this is traversing a list - spill?
    */

    enum intr_level old_level = intr_disable();

    while (true) {


        struct frame_entry *entry = clock[clock_hand];

        uint32_t *pagedir = entry->owner->pagedir; 
        void *page = entry->page;

        /*
        here we basically check if a page has been accessed
            if it has: then we check if its dirty: 
                if it is: then we write back to whatever we are storing stuff on
            else: we basically set the page as accessed, and the clock ticks and moves to the next frame entry on the clock
        */

        if (!pagedir_is_accessed(pagedir, page)) {
            if (pagedir_is_dirty(pagedir, page)) {

                //TODO: Write a function where we can write back to the storage place ?? is it a file system. only Mother knows. 

                //writing back to the swap space

                size_t swap_slot_id = swap_out(page);

                if (swap_slot == SWAP_ERROR) {
                    PANIC("The swap space is full! Unable to evict a page from the frame table.")
                }

                struct page_entry *page_entry = malloc(sizeof(struct page_entry));

                if (page_entry == NULL) {
                    PANIC("Failed to allocate memory for the new page entry to record that a page has been swapped out of memory to swap space")
                }

                page_entry->vaddr = page;
                page_entry->source = SWAP;
                page_entry->writable = entry->writeable;
                page_entry->data.swap_data.swap_slot_id = swap_slot_id;

                if (!add_page_entry(&entry->owner->supp_page_table, page_entry)) {
                    free(page_entry);
                    PANIC("Failed to add page entry to the supplemental page table for the current thread")
                }

            }

            pagedir_clear_page(pagedir, page);
            hash_delete(&frame_table, &entry -> hash_elem);
            void *frame_addr = entry -> frame_addr;
            free(entry);
            free_frame_by_addr(frame_addr)

            intr_set_level(old_level);

            return frame_addr; 

        } else {
            pagedir_set_accessed(pagedir, page, false); 

            clock_hand++; 
            
            if (clock_hand >= frame_no) {
                clock_hand = 0;
            }
        }
    }
}

//question: any faster way of shifting entries in clock?
void free_frame_by_addr(void *frame_addr) {

    for (size_t i = 0; i < frame_no; i++) {

        struct frame_entry *entry = clock[i]; 

        if (entry->frame_addr == frame_addr) {

            hash_delete(&frame_table, &(entry->hash_elem)); 

            palloc_free_page(frame_addr);

            free(entry);

            for (size_t j = i; j < frame_no - 1; j++) {
                clock[j] = clock[j+1]; 
            }

            clock[frame_no - 1] = NULL; //dangling end ? 

            frame_no--;

            if (clock_hand >= frame_no) {
                clock_hand = 0; 
            }
            return;

        }


    }


}

/*
pagedir doesn't have any info of any swapped out pages, so we will need to dela with these (using a supplemental page table)
*/
void free_frame_entry(struct hash_elem *e, void *aux UNUSED) {

    struct frame_entry *entry = hash_entry(e, struct frame_entry, hash_elem);

    free_frame_by_addr(entry->frame_addr); 

}

void destroy_frame_table(void) {

    hash_destroy(&frame_table, free_frame_entry);

    if (clock != NULL) {
        free(clock);
        clock = NULL;
    }

    frame_no = 0
    clock_hand = 0; 

}

void free_frames_for_current_thread(void) {

    struct thread *t = thread_current();

    enum intr_level old_level = intr_disable();

    //standard boilerplate for how to traverse a hash table (do we mention this in preliminaries?)

    struct hash_iterator it;
    hash_first(&it, &frame_table);

    while (hash_next(&it)) {

        struct frame_entry *entry = hash_entry(hash_cur(&it), struct frame_entry, hash_elem);

        if (entry->owner == t) {
            free_frame_by_addr(entry->frame_addr);
        }


    }

    intr_set_level(old_level); 



}

void resize_clock(void) {

    size_t new_capacity = clock_capacity * 2;
    struct frame_entry **new_clock = realloc(clock, new_capacity * sizeof(struct frame_entry *));

    if (new_clock == NULL) {
        PANIC("failed to resize clock array");
    }

    clock = new_clock;
    clock_capacity = new_capacity;

}
