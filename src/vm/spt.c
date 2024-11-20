//
// Created by sr1923 on 20/11/24
//

#include "vm/supplemental_page_table.h"
#include "lib/kernel/hash.h"
#include "threads/malloc.h"

//This is a lookup table (helps us avoid the switch case)
static page_load_func page_load_handlers[] = {
        [PAGE_FILE] = page_load_file,
        [PAGE_SWAP] = page_load_swap,
        [PAGE_ZERO] = page_load_zero,
};

unsigned spte_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct spte *entry = hash_entry(e, struct spte, hash_elem);
    return hash_bytes(&entry->upage, sizeof(entry->upage));
}

bool spte_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct spte *entry_a = hash_entry(a, struct spte, hash_elem);
    const struct spte *entry_b = hash_entry(b, struct spte, hash_elem);
    return entry_a->upage < entry_b->upage;
}

void spt_init(struct thread *t) {
    hash_init(&t->spt, spte_hash, spte_less, NULL);
}

bool spt_insert(struct thread *t, struct spte *entry) {
    struct hash_elem *result = hash_insert(&t->spt, &entry->hash_elem);
    return result == NULL;
}

struct spte *spt_lookup(struct thread *t, void *upage) {
    struct spte temp;
    temp.upage = upage;

    struct hash_elem *e = hash_find(&t->spt, &temp.hash_elem);
    return e ? hash_entry(e, struct spte, hash_elem) : NULL;
}

void spt_delete(struct thread *t, void *upage) {
    struct spte temp;
    temp.upage = upage;

    struct hash_elem *e = hash_delete(&t->spt, &temp.hash_elem);
    if (e) {
        struct spte *entry = hash_entry(e, struct spte, hash_elem);
        free(entry);
    }
}


void spt_destroy(struct thread *t) {
    hash_destroy(&t->spt, spte_destroy);
}

void spte_destroy(struct hash_elem *e, void *aux UNUSED) {
    struct spte *entry = hash_entry(e, struct spte, hash_elem);
    free(entry);
}

#include "spt.h"
