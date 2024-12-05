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


static struct hash frame_table;
static struct list recency_list;  // List of frame entries ordered by recency
static struct list_elem *clock_hand;
static struct lock frame_table_lock;
static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
//static void *frame_evict(void);
static struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);
static struct frame_entry *select_victim_frame(void);

// static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
// static void *frame_evict(void);
// static struct frame_entry *select_victim_frame(void);

static 
unsigned frame_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    return hash_bytes(&fte->kpage, sizeof fte->kpage);
}
static 
bool frame_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct frame_entry *fte_a = hash_entry(a, struct frame_entry, hash_elem);
    const struct frame_entry *fte_b = hash_entry(b, struct frame_entry, hash_elem);
    return fte_a->kpage < fte_b->kpage;
}

void frame_table_init(void) {
    list_init(&recency_list);
    hash_init(&frame_table, frame_hash_func, frame_less_func, NULL);
    lock_init(&frame_table_lock);
    clock_hand = NULL;
}
void *frame_allocate_pinned() {
    void *kpage = frame_allocate(NULL, NULL);
    struct frame_entry *fte = frame_lookup(kpage);
    fte->is_pinned = true;
    return kpage;
}
void *frame_allocate(void *upage, struct thread *owner) {

    // Obtain frame from user pool
    void *kpage = palloc_get_page(PAL_USER | PAL_ZERO);

    if (kpage == NULL) {
        // Evict frame using clock algorithm
        // we could just return the evicted frame from frame evict
        // instead of just calling palloc_get_page again

        frame_evict();
        kpage = palloc_get_page(PAL_USER | PAL_ZERO);  
        ASSERT (kpage);      
    }

    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    ASSERT (fte != NULL);

    fte->kpage = kpage;
    fte->owner = owner;
    fte->upage = upage;
    fte->is_pinned = false;
    list_init(&fte->owner_list);
    lock_acquire(&frame_table_lock);
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);

    list_push_back(&recency_list, &fte->list_elem);

    lock_release(&frame_table_lock);
   

    return kpage;
}

// Free the frame and remove the entry from the frame table
void frame_free(void *kpage) {

    struct frame_entry *fte = frame_lookup(kpage);
    lock_acquire(&frame_table_lock);
    if (fte == NULL){
        lock_release(&frame_table_lock);
        return;
    }
    else {
        hash_delete(&frame_table, &fte->hash_elem);
        list_remove(&fte->list_elem);
        // printf("freeing frame:%x, and upage:%x\n", fte->kpage, fte->upage);
        if (!fte->is_pinned){
            pagedir_clear_page(fte->owner->pagedir, fte->upage);
        }
        palloc_free_page(fte->kpage);
        free(fte);
        lock_release(&frame_table_lock);
        return;

    }
}

void destroy_frame_table(void) {
    lock_acquire(&frame_table_lock);
    hash_destroy(&frame_table, frame_table_destructor);
    lock_release(&frame_table_lock);
}
static 
void frame_table_destructor(struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    palloc_free_page(fte->kpage);
    free(fte);
}
 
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
        if (fte->is_pinned){
            clock_hand = list_next(clock_hand);
            if (clock_hand == list_end(&recency_list)) {
                clock_hand = list_begin(&recency_list);
            }
            continue;
        }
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


static
struct frame_entry *get_oldest(void) {
    struct list_elem *head =  list_begin(&recency_list);
    struct frame_entry *head_entry = list_entry(head, struct frame_entry, list_elem);
    return head_entry;
}
//static 
void frame_evict(void) {
    // struct frame_entry *victim = select_victim_frame();
    struct frame_entry *victim = get_oldest();

    for (struct list_elem *current = list_begin(&victim->owner_list); current != list_end(&victim->owner_list); current = list_next(current)){
        struct owner_entry *current_entry = list_entry(current, struct owner_entry, list_elem);
        pagedir_clear_page(current_entry->owner->pagedir, current_entry->upage);
    }

    lock_acquire(&frame_table_lock);

    struct spte *spte = spt_lookup(victim->owner, victim->upage);
    /* If no SPTE, the we create swap slot for it
        This corresponds to a stack page*/
    if (spte == NULL) {
        spte = spt_create_swap_entry(victim->upage, swap_out(victim->kpage));
        spt_insert(victim->owner, spte);
        
        // printf("Swapping out frame: %x, upage: %x, swapslot: %i\n", victim->kpage, spte->upage, SPTE_SWAP(spte)); 
    } 
    else {
        if (pagedir_is_dirty(victim->owner->pagedir, victim->upage)) {
            if (spte->is_data_segment){
                spte->type = PAGE_SWAP;
                SPTE_SWAP(spte) = swap_out(victim->kpage);
                // printf("Swapping out frame: %x, upage: %x, swapslot: %i\n", victim->kpage, spte->upage, SPTE_SWAP(spte));
            }
            else if (spte->type == PAGE_FILE) {
                file_write_at(SPTE_FILE(spte, file), victim->upage, SPTE_FILE(spte, read_bytes), SPTE_FILE(spte, offset));
            } else if (spte->type == PAGE_SWAP){
                SPTE_SWAP(spte) = swap_out(victim->kpage);
            }
        }
        if (spte->type == PAGE_FILE && !spte->writable) {
            fm_table_remove(SPTE_FILE(spte, file), SPTE_FILE(spte, offset));
        }
    }
    lock_release(&frame_table_lock);
    frame_free(victim->kpage);

}
