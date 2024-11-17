#include "vm/frame.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "userprog/pagedir.h"
#include "devices/timer.h"
#include "lib/kernel/hash.h"

struct hash frame_table; 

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
}
void *frame_allocate(void *page) {

    void *frame = palloc_get_page(PAL_USER);

    if (frame == NULL) {

        frame = frame_evict() //TODO: define this later on 

    }



}
void frame_free(void *frame_addr);
void *frame_evict(void); 