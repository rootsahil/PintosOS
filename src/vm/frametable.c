#include "vm/frametable.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "lib/kernel/hash.h"
#include "threads/synch.h"
#include "spt.h"
#include "vm/filemap.h"

static struct hash frame_table;
static struct lock frame_table_lock;

unsigned frame_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    return hash_bytes(&fte->page, sizeof fte->page);
}

bool frame_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct frame_entry *fte_a = hash_entry(a, struct frame_entry, hash_elem);
    const struct frame_entry *fte_b = hash_entry(b, struct frame_entry, hash_elem);
    return fte_a->page < fte_b->page;
}

void init_frame_table(void) {
    hash_init(&frame_table, frame_hash_func, frame_less_func, NULL);
    lock_init(&frame_table_lock);

    //TODO: Initialise clock
}

void *frame_allocate(void *page, struct thread *owner) {
    lock_acquire(&frame_table_lock);
    void *frame = palloc_get_page(PAL_USER);
    if (frame == NULL) {
        lock_release(&frame_table_lock);
        PANIC("Out of memory: Cannot allocate frame");

        //TODO: Call the clock eviction func
    }

    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    if (fte == NULL) {
        lock_release(&frame_table_lock);
        PANIC("Out of memory: Cannot allocate frame table entry");
    }

    fte->frame_addr = frame;
    fte->owner = owner;
    fte->page = page;
    hash_insert(&frame_table, &fte->hash_elem);
    lock_release(&frame_table_lock);

    return frame;
}

void frame_free(void *frame) {
    lock_acquire(&frame_table_lock);
    struct hash_iterator i;
    hash_first(&i, &frame_table);
    while (hash_next(&i)) {
        struct frame_entry *fte = hash_entry(hash_cur(&i), struct frame_entry, hash_elem);
        if (fte->frame_addr == frame) {
            hash_delete(&frame_table, &fte->hash_elem);
            palloc_free_page(frame);
            free(fte);
            lock_release(&frame_table_lock);
            return;
        }
    }
    lock_release(&frame_table_lock);
    PANIC("Frame not found in frame table");
}

void destroy_frame_table(void) {
    lock_acquire(&frame_table_lock);
    hash_destroy(&frame_table, frame_table_destructor);
    lock_release(&frame_table_lock);
}

void frame_table_destructor(struct hash_elem *e, void *aux UNUSED) {
    struct frame_entry *fte = hash_entry(e, struct frame_entry, hash_elem);
    palloc_free_page(fte->frame_addr);
    free(fte);
}

struct frame_entry *frame_lookup(void *page) {
    struct frame_entry temp;
    temp.page = page;

    struct hash_elem *e = hash_find(&frame_table, &temp.hash_elem);
    return e != NULL ? hash_entry(e, struct frame_entry, hash_elem) : NULL;
}

struct frame_entry *frame_insert(void *frame, void *page, struct thread *owner) {
    struct frame_entry *fte = malloc(sizeof(struct frame_entry));
    if (fte == NULL) {
        return NULL;
    }

    fte->frame_addr = frame;
    fte->page = page;
    fte->owner = owner;

    lock_acquire(&frame_table_lock);
    struct hash_elem *result = hash_insert(&frame_table, &fte->hash_elem);
    lock_release(&frame_table_lock);

    if (result != NULL) {
        free(fte);
        return NULL;
    }

    return fte;
}

struct frame_entry *select_victim_frame(void) {

    struct hash_iterator clock_hand;
    bool init = false;

    if (!init) {
        hash_first(&clock_hand, &frame_table);
        init = true;
    }

    while(true) {

        if (!hash_next(&clock_hand)) {

            hash_first(&clock_hand, &frame_table);
            continue;
        }

        struct frame_entry *fte = hash_entry(hash_cur(&clock_hand));

        if (pagedir_is_accessed(fte->owner->pagedir, fte-> page)) {
            pagedir_set_accessed(fte->owner->pagedir, fte->page, false );

        } else {
            return fte;
        }


    }


}

void *frame_evict(void) {
    lock_acquire(&frame_table_lock);

    struct frame_entry *victim = select_victim_frame();

    if (victim == NULL) {
        PANIC("no frame is availabe : (");
    }

    struct thread *owner = victim->owner;
    struct spte *spte = spt_lookup(owner, victim->page);

    if (spte->type == PAGE_FILE && !spte->writable) {
        spte->is_in_memory = false;
    } else if (pagedir_is_dirty(victim->owner->pagedir, spte->upage)) {
        spte->swap_slot = swap_out(victim->frame_addr);
        spte->is_in_memory = false;
        spte->is_in_swap = true;
    } else {
        spte->is_in_memory = false;
    }

    hash_delete(&frame_table, &victim->hash_elem);
    fm_table_decrement_ref(victim->frame_addr);

    pagedir_clear_page(victim->owner->pagedir, spte->upage);
    lock_release(&frame_table_lock);
}