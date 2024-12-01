#include "vm/frametable.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "lib/kernel/hash.h"
#include "threads/synch.h"
#include "spt.h"
#include "vm/filemap.h"
#include "devices/swap.h"
#include "lib/kernel/bitmap.h"

static struct hash frame_table;
static struct list recency_list;  // List of frame entries ordered by recency
static struct list_elem *clock_hand;
static struct lock frame_table_lock;
static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
//static void *frame_evict(void);
struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);
static struct frame_entry *select_victim_frame(void);
struct frame_entry *frame_lookup(void *frame_addr);

// static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
// static void *frame_evict(void);
// static struct frame_entry *select_victim_frame(void);

static 
unsigned frame_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    return hash_bytes(&fte->frame_addr, sizeof fte->frame_addr);
}
static 
bool frame_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct frame_entry *fte_a = hash_entry(a, struct frame_entry, hash_elem);
    const struct frame_entry *fte_b = hash_entry(b, struct frame_entry, hash_elem);
    return fte_a->frame_addr < fte_b->frame_addr;
}

void frame_table_init(void) {
    list_init(&recency_list);
    hash_init(&frame_table, frame_hash_func, frame_less_func, NULL);
    lock_init(&frame_table_lock);
    clock_hand = NULL;
}

void *frame_allocate(void *upage, struct thread *owner) {

    // Obtain frame from user pool
    void *frame = palloc_get_page(PAL_USER);
    if (frame == NULL) {
        // Evict frame using clock algorithm
        frame_evict();
        frame = palloc_get_page(PAL_USER);        
    }

    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    ASSERT (fte != NULL);

    fte->frame_addr = frame;
    fte->owner = owner;
    fte->upage = upage;
    lock_acquire(&frame_table_lock);
    hash_insert(&frame_table, &fte->hash_elem);
    lock_release(&frame_table_lock);

    return frame;
}

// Free the frame and remove the entry from the frame table
void frame_free(void *frame) {
    struct frame_entry *fte = frame_lookup(frame);
    lock_acquire(&frame_table_lock);
    if (fte != NULL) {
        hash_delete(&frame_table, &fte->hash_elem);
        palloc_free_page(fte->frame_addr);
        free(fte);
    }
    lock_release(&frame_table_lock);
}

void destroy_frame_table(void) {
    lock_acquire(&frame_table_lock);
    hash_destroy(&frame_table, frame_table_destructor);
    lock_release(&frame_table_lock);
}
static 
void frame_table_destructor(struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    palloc_free_page(fte->frame_addr);
    free(fte);
}
 
struct frame_entry *frame_lookup(void *frame_addr) {
    lock_acquire(&frame_table_lock);
    struct frame_entry tmp;
    tmp.frame_addr = frame_addr;

    struct hash_elem *e = hash_find(&frame_table, &tmp.hash_elem);
    if (e == NULL){
        return NULL;
    }
    struct frame_entry *res = hash_entry(e, struct frame_entry, hash_elem);
    lock_release(&frame_table_lock);
    return res;
}
 
struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner) {
    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    if (fte == NULL) {
        return NULL;
    }

    fte->frame_addr = frame;
    fte->upage = page;
    fte->owner = owner;

    lock_acquire(&frame_table_lock);
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);
    lock_release(&frame_table_lock);

    if (result != NULL) { // when equal element exists in the table 
        free(fte);
        return NULL;
    }

    return fte;
}

static
struct frame_entry *select_victim_frame(void) {
    lock_acquire(&frame_table_lock);
    
    if (list_empty(&recency_list)) {
        lock_release(&frame_table_lock);
        return NULL;
    }

    // Initialize clock_hand if needed
    if (clock_hand == NULL || clock_hand == list_end(&recency_list)) {
        clock_hand = list_begin(&recency_list);
    }

    while (true) {
        struct frame_entry *fte = list_entry(clock_hand, struct frame_entry, list_elem);

        if (pagedir_is_accessed(fte->owner->pagedir, fte->upage)) {
            pagedir_set_accessed(fte->owner->pagedir, fte->upage, false);
            clock_hand = list_next(clock_hand);
            if (clock_hand == list_end(&recency_list)) {
                clock_hand = list_begin(&recency_list);
            }
        } else {
            // Move clock hand before returning
            clock_hand = list_next(clock_hand);
            if (clock_hand == list_end(&recency_list)) {
                clock_hand = list_begin(&recency_list);
            }
            lock_release(&frame_table_lock);
            return fte;
        }
    }
}
//static 
void *frame_evict(void) {
    lock_acquire(&frame_table_lock);

    struct frame_entry *victim = select_victim_frame();
    
    // Remove frame from frame table 
    // or do we directly swap? 
    // we could potentially just directly swap the owner of the frame.
    // instead of freeing it and then swapping it


    struct thread *owner = victim->owner;

    /* Check if the page is already in SPT*/
    struct spte *spte = spt_lookup(owner, victim->upage);
    if (spte == NULL) {
        spte = spt_create_swap_entry(victim->upage, 0);
    }

    if (spte->type == PAGE_FILE && !spte->writable) {
        // non-writable file-backed page 
        spte->is_in_memory = false;
    } 

    else if (spte->is_in_swap) {
        // page already in swap 
        spte->is_in_memory = false; 
    }

    // clean page 
    else if (!pagedir_is_dirty(owner->pagedir, spte->upage)) { // clean page 
        spte->is_in_memory = false;
    }

    // Write back to swap if page is dirty 
    else {

        if (spte->type == PAGE_FILE) {
            // Write back to the file system
            file_seek(spte->data.file.file, spte->data.file.offset);
            file_write(spte->data.file.file, victim->frame_addr, spte->data.file.read_bytes);
            
    } else {
                
            size_t swap_slot = swap_out(victim->frame_addr);

            // If no frame can be evicted without allocating a swap slot, 
            // but swap is full, panic the kernel.
            if (swap_slot == BITMAP_ERROR)
            {
                PANIC("Swap is full, cannot evict frame.");
            }
            
            spte->data.swap.swap_slot = swap_slot;
            spte->is_in_swap = true;
        }
        spte->is_in_memory = false;
    } 


    frame_free(victim->frame_addr);

    hash_delete(&frame_table, &victim->hash_elem);
    fm_table_decrement_ref(victim->frame_addr);

    pagedir_clear_page(owner->pagedir, spte->upage);
    // TODO: remove references to frame from any page table which refers to it 
    lock_release(&frame_table_lock);
}