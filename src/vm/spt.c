//
// Created by sr1923 on 20/11/24
//

#include "vm/spt.h"
#include "lib/kernel/hash.h"
#include "threads/malloc.h"
#include "userprog/exception.h"

static void spte_destroy(struct hash_elem *e, void *aux UNUSED);

static unsigned spte_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct spte *entry = hash_entry(e, struct spte, hash_elem);
    return hash_bytes(&entry->page, sizeof(entry->upage));
}

bool spte_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct spte *entry_a = hash_entry(a, struct spte, hash_elem);
    const struct spte *entry_b = hash_entry(b, struct spte, hash_elem);
    return entry_a->upage < entry_b->upage;
}

void spt_init(struct thread *t) {
    hash_init(&t->spt, spte_hash, spte_less, NULL);
}

bool spt_insert(struct thread *t, void *upage, enum page_type type, bool writable,
                struct file *file, off_t offset, size_t read_bytes, size_t zero_bytes, 
                size_t swap_slot) 
{
    struct spte *entry = malloc(sizeof(struct spte));
    ASSERT (entry != NULL);
    entry->page = pg_round_down(upage);
    entry->upage = upage;
    entry->type = type;
    entry->writable = writable;
    entry->is_in_memory = false;
    entry->is_in_swap = false;
    entry->file = file;
    entry->offset = offset;
    entry->read_bytes = read_bytes;
    entry->zero_bytes = zero_bytes;
    entry->swap_slot = swap_slot;

    struct hash_elem *result = hash_insert(&t->spt, &entry->hash_elem);
    return result == NULL;
}

struct spte *spt_lookup(struct thread *t, void *upage) {
    struct spte temp;
    temp.page = pg_round_down(upage);

    struct hash_elem *e = hash_find(&t->spt, &temp.hash_elem);
    return e ? hash_entry(e, struct spte, hash_elem) : NULL;
}

void spt_delete(struct thread *t, void *upage) {
    struct spte temp;
    temp.page = pg_round_down(upage);

    struct hash_elem *e = hash_delete(&t->spt, &temp.hash_elem);
    if (e) {
        struct spte *entry = hash_entry(e, struct spte, hash_elem);
        free(entry);
    }
}


void spt_destroy(struct thread *t) {
    hash_destroy(&t->spt, spte_destroy);
}

static void spte_destroy(struct hash_elem *e, void *aux UNUSED) {
    struct spte *entry = hash_entry(e, struct spte, hash_elem);
    free(entry);
}

#include "spt.h"
