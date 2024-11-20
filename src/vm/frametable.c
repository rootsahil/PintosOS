#include "vm/frametable.h"
#include "threads/palloc.h"
#include "threads/malloc.h"
#include "lib/kernel/hash.h"
#include "threads/synch.h"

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