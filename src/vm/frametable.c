#include "vm/frametable.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "lib/kernel/hash.h"
#include "threads/synch.h"
#include "vm/spt.h"
#include "vm/filemap.h"
#include "devices/swap.h"
#include "lib/kernel/bitmap.h"


static struct hash frame_table;
static struct list recency_list;  // List of frame entries ordered by recency
static struct list_elem *clock_hand;
static struct lock frame_table_lock;
static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
//static void *frame_evict(void);
static struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);
static struct frame_entry *select_victim_frame(void);
struct frame_entry *frame_lookup(void *upage);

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

void *frame_allocate(void *upage, struct thread *owner) {
    // Obtain frame from user pool
    void *kpage = palloc_get_page(PAL_USER);

    if (kpage == NULL) {
        // Evict frame using clock algorithm
        frame_evict();
        kpage = palloc_get_page(PAL_USER);  
        ASSERT (kpage);      
    }
    // struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    // ASSERT (fte != NULL);

    // fte->frame_addr = frame;
    // list_init(fte->owners);
    // list_push_back(fte->owners, &owner->owner_elem);
    // fte->upage = upage;
    // printf("frame:%x for upage:%x\n", frame, upage);

    // struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    // ASSERT (fte != NULL);

    // fte->kpage = kpage;
    // fte->owner = owner;
    // fte->upage = upage;
    frame_insert(kpage, upage, owner);

    return kpage;
}

// Free the frame and remove the entry from the frame table
void frame_free(void *kpage) {
    struct frame_entry *fte = frame_lookup(kpage);
    if (fte != NULL) {
        lock_acquire(&frame_table_lock);
        hash_delete(&frame_table, &fte->hash_elem);
        list_remove(&fte->list_elem);
        // printf("freeing frame:%x, and upage:%x\n", fte->kpage, fte->upage);
        // pagedir_clear_page(fte->owner->pagedir, fte->upage);
        palloc_free_page(fte->kpage);
        free(fte);
        lock_release(&frame_table_lock);

        palloc_free_page(fte->frame_addr);
        // pagedir_clear_page(fte->owner->pagedir, fte->upage);

        for (struct list_elem *current = list_begin(&fte->owners); current != list_end(&fte->owners); current = list_next(current)){
            struct thread *cur_owner = list_entry(current, struct thread, owner_elem);
            pagedir_clear_page(cur_owner->pagedir, fte->upage);
        }

        free(fte);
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
 
static struct frame_entry *frame_insert(void *kpage, void *upage, struct thread *owner) {
    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    if (fte == NULL) {
        return NULL;
    }

    lock_acquire(&frame_table_lock);
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);
    list_push_back(&recency_list, &fte->list_elem);
    lock_release(&frame_table_lock);

    if (result != NULL) { // when equal element exists in the table 
            free(fte);
            struct frame_entry *existingentry = hash_entry(result, struct frame_entry, hash_elem);
            ASSERT(existingentry);
            list_push_back(&existingentry->owners, &owner->owner_elem);
            return existingentry;
        }

    fte->kpage = kpage;
    fte->upage = upage;
    // fte->owner = owner;
    fte->is_accessed = false;
    list_init(&fte->owners);
    list_push_back(&fte->owners, &owner->owner_elem);
    
    list_init(&fte->thread_upage_pairs);
    struct thread_upage_pair *tup = malloc(sizeof(struct thread_upage_pair));
    tup->thread = owner;
    tup->upage = upage; 
    list_push_back(&fte->thread_upage_pairs, &tup->thread_upage_elem);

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

        struct list_elem *owner_t; 

        for (owner_t = list_begin (&fte->owners); owner_t != list_end (&fte->owners); owner_t = list_remove (owner_t))
        {
            struct thread *cur_owner = list_entry(owner_t, struct thread, owner_elem);
            
            if (pagedir_is_accessed(cur_owner->pagedir, fte->upage)) {
                fte->is_accessed = true;
                pagedir_set_accessed(cur_owner->pagedir, fte->upage, false);
            }

        }
        
        if (fte->is_accessed) {
            fte->is_accessed = false;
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


struct thread_upage_pair *thread_upage_lookup(struct thread *t, struct frame_entry *fte) {
    struct list_elem *e;
    for (e = list_begin(&fte->thread_upage_pairs); e != list_end(&fte->thread_upage_pairs); e = list_next(e)) {
        struct thread_upage_pair *tup = list_entry(e, struct thread_upage_pair, thread_upage_elem);
        if (tup->thread == t) {
            return tup;
        }
    }
    return NULL;
}

//static 
void *frame_evict(void) {
    struct frame_entry *victim = select_victim_frame();
    ASSERT (victim);

    // remove the frame from all owner thread's pagedir

    struct list_elem *owner_t; 

    for (owner_t = list_begin (&victim->owners); owner_t != list_end (&victim->owners); owner_t = list_remove (owner_t))
     {
        struct thread *t = list_entry(owner_t, struct thread, owner_elem);

        struct thread_upage_pair *tup = thread_upage_lookup(t, victim);
        
        pagedir_clear_page(t->pagedir, tup->upage);

        // each thread has its own upage which maps to the frame that we want to evict
        // the victim has the upage of the thread which (whixh first loaded it into memory) it only. 
        // so we need to store the information of (thread, upage) for every thread which maps to the frame in frame_entry. 
     }


    // all threads in owner list point to the same frame, so just get the first one. 
    struct list_elem *e = list_front(&victim->owners);

    struct thread *an_owner_thread = list_entry(e, struct thread, owner_elem);

    struct spte *spte = spt_lookup(an_owner_thread, victim->upage);

    /* If no SPTE, the we create swap slot for it*/
    if (spte == NULL) {
        struct spte *spte = spt_create_swap_entry(victim->upage, swap_out(victim->frame_addr));
        spt_insert(an_owner_thread, spte);
    } 
    else { // adapt for list of owner threads?
        if (pagedir_is_dirty(an_owner_thread, victim->upage)) {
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
    }

    frame_free(victim->kpage);

}
