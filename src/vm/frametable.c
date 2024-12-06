#include "vm/frametable.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "lib/kernel/hash.h"
#include "threads/synch.h"
#include "vm/spt.h"
#include "vm/filemap.h"
#include "devices/swap.h"
#include "lib/kernel/bitmap.h"
#include "vm/filemap.h"

#define MAX_ITERATIONS 5
static struct hash frame_table;                                             // frame table instance
static struct hash_iterator clock_hand;                                        // clock hand used for victim frame selection
static struct lock frame_table_lock;                                        // lock over the frame table
static struct frame_entry *select_victim_frame(void);                       // chooses which frame to be evicted

/* hash function for frame table */
static unsigned frame_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    return hash_bytes(&fte->kpage, sizeof fte->kpage);
}
/* comparison function for frame table */
static bool frame_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct frame_entry *fte_a = hash_entry(a, struct frame_entry, hash_elem);
    const struct frame_entry *fte_b = hash_entry(b, struct frame_entry, hash_elem);
    return fte_a->kpage < fte_b->kpage;
}
/* initialises the frame table, its lock, recency lst, and sets clock hand to NULL */
void frame_table_init(void) {
    hash_init(&frame_table, frame_hash_func, frame_less_func, NULL);
    lock_init(&frame_table_lock);
}

/* allocates a pinned frame, which can't be removed by eviction */
void *frame_allocate_pinned() {
    void *kpage = frame_allocate(NULL, NULL);
    struct frame_entry *fte = frame_lookup(kpage);
    fte->is_pinned = true;
    return kpage;
}
/* allocates a frame, and creates and inserts an entry into the frame table for it, returns the frame */
void *frame_allocate(void *upage, struct thread *owner) {
    lock_acquire(&frame_table_lock);

    // Obtain frame from user pool
    void *kpage = palloc_get_page(PAL_USER | PAL_ZERO);
    
    // if no frame can be obtained, evict
    if (kpage == NULL) { 
        frame_evict();
        kpage = palloc_get_page(PAL_USER | PAL_ZERO);  
        ASSERT (kpage);      
    }

    // create frame table entry and insert
    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    ASSERT (fte != NULL);
    fte->kpage = kpage;
    fte->owner = owner;
    fte->upage = upage;
    fte->is_pinned = false;
    list_init(&fte->owner_list);
    
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);
    lock_release(&frame_table_lock);
   
    return kpage;
}

/* free given frame and remove its entry from the frame table */ 
void frame_free(void *kpage) {

    struct frame_entry *fte = frame_lookup(kpage);
    /* May be called from frame_evict */
    lock_acquire(&frame_table_lock);

    if (fte != NULL) {
        hash_delete(&frame_table, &fte->hash_elem);
        if (!fte->is_pinned){
            pagedir_clear_page(fte->owner->pagedir, fte->upage);
        }
        palloc_free_page(fte->kpage);
        free(fte);
    
    }
    lock_release(&frame_table_lock);
    
}

static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED) { // destructor for frame_table_destroy
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    palloc_free_page(fte->kpage);
    free(fte);
}
 

/* destroys the frame table */
void destroy_frame_table(void) {
    lock_acquire(&frame_table_lock);
    hash_destroy(&frame_table, frame_table_destructor);
    lock_release(&frame_table_lock);
}

/* returns the frame entry for a given frame, or NULL if not in the frame table */
struct frame_entry *frame_lookup(void *kpage) {
    struct frame_entry tmp;
    tmp.kpage = pg_round_down(kpage);

    lock_acquire(&frame_table_lock);
    struct hash_elem *e = hash_find(&frame_table, &tmp.hash_elem);
    lock_release(&frame_table_lock);

    if (e == NULL){
        return NULL;
    }
    struct frame_entry *res = hash_entry(e, struct frame_entry, hash_elem);
    return res;
}

// chooses which frame to be evicted 
static struct frame_entry *select_victim_frame(void) {

    
    
    if (hash_empty(&frame_table)) {
        return NULL;
    }
    int iterations = 0;
    while (true && iterations < MAX_ITERATIONS) {
        
         // Initialize clock_hand if needed
        if (!hash_cur(&clock_hand) || !hash_next(&clock_hand)) {
            hash_first(&clock_hand, &frame_table); 
            iterations++;
        }
        
        struct frame_entry *fte = hash_entry(hash_cur(&clock_hand), struct frame_entry, hash_elem);     

        if (fte->is_pinned){
            hash_next(&clock_hand);
            continue;
        }
        struct list_elem *owner_t; 

        for (owner_t = list_begin (&fte->owner_list); owner_t != list_end (&fte->owner_list); owner_t = list_next (owner_t))
        {
            struct thread *cur_owner = list_entry(owner_t, struct thread, owner_elem);
            
            if (pagedir_is_accessed(cur_owner->pagedir, fte->upage)) {
                fte->is_accessed = true;
                pagedir_set_accessed(cur_owner->pagedir, fte->upage, false);
            }

        }
        
        if (fte->is_accessed) {
            fte->is_accessed = false;
            hash_next(&clock_hand);
            continue;

        } else {
            // Move clock hand before returning
            hash_next(&clock_hand);
            return fte;
        }
    }
}

//evicts a frame 
void frame_evict(void) {
    ASSERT (lock_held_by_current_thread(&frame_table_lock));
    struct frame_entry *victim = select_victim_frame();

    for (struct list_elem *current = list_begin(&victim->owner_list); current != list_end(&victim->owner_list); current = list_next(current)){
        struct owner_entry *current_entry = list_entry(current, struct owner_entry, list_elem);
        pagedir_clear_page(current_entry->owner->pagedir, current_entry->upage);
        free(current_entry);
    }


    struct spte *spte = spt_lookup(victim->owner, victim->upage);
    /* If no SPTE, the we create swap slot for it
        This corresponds to a stack page*/
    if (spte == NULL) {
        lock_release(&frame_table_lock);
        spte = spt_create_swap_entry(victim->upage, swap_out(victim->kpage));
        lock_acquire(&frame_table_lock);
        spt_insert(victim->owner, spte);
        spte->state = IS_IN_SWAP;

        // printf("Swapping out frame: %x, upage: %x, swapslot: %i\n", victim->kpage, spte->upage, SPTE_SWAP(spte)); 
    } 
    else {
        if (pagedir_is_dirty(victim->owner->pagedir, victim->upage)) {
            if (spte->is_data_segment){
                spte->type = PAGE_SWAP;
                lock_release(&frame_table_lock);
                SPTE_SWAP(spte) = swap_out(victim->kpage);
                lock_acquire(&frame_table_lock);

                spte->state = IS_IN_SWAP;
                // printf("Swapping out frame: %x, upage: %x, swapslot: %i\n", victim->kpage, spte->upage, SPTE_SWAP(spte));
            }
            else if (spte->type == PAGE_FILE) {
                lock_acquire(&file_lock);
                lock_release(&frame_table_lock);
                file_write_at(SPTE_FILE(spte, file), victim->upage, SPTE_FILE(spte, read_bytes), SPTE_FILE(spte, offset));
                lock_release(&file_lock);
                lock_acquire(&frame_table_lock);

                spte->state = IS_NOT_LOADED;
            } else if (spte->type == PAGE_SWAP){
                lock_release(&frame_table_lock);
                SPTE_SWAP(spte) = swap_out(victim->kpage);
                lock_acquire(&frame_table_lock);

                spte->state = IS_IN_SWAP;

            }
        }
        if (spte->type == PAGE_FILE && !spte->writable) {
            fm_table_remove(SPTE_FILE(spte, file), SPTE_FILE(spte, offset));
        }
    }

    hash_delete(&frame_table, &victim->hash_elem);
    if (!victim->is_pinned){
        pagedir_clear_page(victim->owner->pagedir, victim->upage);
    }
    palloc_free_page(victim->kpage);
    free(victim);
}
