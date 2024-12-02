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
static struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner);
static struct frame_entry *select_victim_frame(void);
static struct frame_entry *frame_lookup(void *upage);

// static void frame_table_destructor(struct hash_elem *e, void *aux UNUSED);
// static void *frame_evict(void);
// static struct frame_entry *select_victim_frame(void);

static 
unsigned frame_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    return hash_bytes(&fte->upage, sizeof fte->upage);
}
static 
bool frame_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct frame_entry *fte_a = hash_entry(a, struct frame_entry, hash_elem);
    const struct frame_entry *fte_b = hash_entry(b, struct frame_entry, hash_elem);
    return fte_a->upage < fte_b->upage;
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
        ASSERT (frame);      
    }
    // printf("frame:%x for upage:%x\n", frame, upage);

    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    ASSERT (fte != NULL);

    fte->frame_addr = frame;
    fte->owner = owner;
    fte->upage = upage;
    frame_insert(frame, upage, owner);

    return frame;
}

// Free the frame and remove the entry from the frame table
void frame_free(void *upage) {
    struct frame_entry *fte = frame_lookup(upage);
    if (fte != NULL) {
        lock_acquire(&frame_table_lock);
        hash_delete(&frame_table, &fte->hash_elem);
        list_remove(&fte->list_elem);
        lock_release(&frame_table_lock);
        // printf("freeing frame:%x, and upage:%x\n", fte->frame_addr, fte->upage);
        pagedir_clear_page(fte->owner->pagedir, fte->upage);
        palloc_free_page(fte->frame_addr);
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
    palloc_free_page(fte->frame_addr);
    free(fte);
}
 
static struct frame_entry *frame_lookup(void *upage) {
    struct frame_entry tmp;
    tmp.upage = upage;

    lock_acquire(&frame_table_lock);
    struct hash_elem *e = hash_find(&frame_table, &tmp.hash_elem);
    lock_release(&frame_table_lock);

    if (e == NULL){
        return NULL;
    }
    struct frame_entry *res = hash_entry(e, struct frame_entry, hash_elem);
    return res;
}
 
static struct frame_entry *frame_insert(void *frame, void *upage, struct thread *owner) {
    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    if (fte == NULL) {
        return NULL;
    }

    fte->frame_addr = frame;
    fte->upage = upage;
    fte->owner = owner;

    lock_acquire(&frame_table_lock);
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);
    list_push_back(&recency_list, &fte->list_elem);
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

    struct frame_entry *victim = select_victim_frame();

    if (victim == NULL) {
        PANIC('no frame to evict : (');
    }




    // printf("victim:%x\n", victim->frame_addr);
    void *first_page = PHYS_BASE - 32;
    // printf("%s\n", thread_current()->name);
    // hex_dump(first_page, first_page, 32, true);
    ASSERT (pagedir_get_page(victim->owner->pagedir, first_page));
    ASSERT (victim);

    struct spte *spte = spt_lookup(victim->owner, victim->upage);
    /* If no SPTE, the we create swap slot for it
        This corresponds to a stack page*/
    if (spte == NULL) {
        spte = spt_create_swap_entry(victim->upage, swap_out(victim->frame_addr));
        spt_insert(victim->owner, spte);
    } 

    else {
        if (pagedir_is_dirty(victim->owner->pagedir, victim->upage)) {
            if (spte->is_segment){
                spte->type = PAGE_SWAP;
                SPTE_SWAP(spte) = swap_out(victim->frame_addr);
            }
            else if (spte->type == PAGE_FILE) {
                file_write_at(SPTE_FILE(spte, file), victim->upage, SPTE_FILE(spte, read_bytes), SPTE_FILE(spte, offset));
            } else {
                SPTE_SWAP(spte) = swap_out(victim->frame_addr);
            }
        }
    }



    frame_free(victim->upage);

}
