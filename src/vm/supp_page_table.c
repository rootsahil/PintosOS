//
// Created by sr1923 on 18/11/24.
//

#include "threads/thread.h"
#include "lib/kernel/hash.h"

unsigned page_hash(const struct hash_elem *e, void *aux UNUSED) {

    const struct page_entry *p = hash_entry(e, struct page_entry, hash_elem);
    return hash_bytes(&p->vaddr, sizeof p->vaddr);

}
bool page_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {

    const struct page_entry *p_a = hash_entry(a, struct page_entry, hash_elem);
    const struct page_entry *p_b = hash_entry(b, struct page_entry, hash_elem);
    return p_a->vaddr < p_b->vaddr;

}

//question: do i initialise in process execute?
void supp_page_table_init(struct hash *supp_page_table) {
    hash_init(supp_page_table, page_hash, page_less, NULL);
}

bool add_page_entry(struct hash *supp_page_table, struct page_entry *entry) {
     return (hash_insert(supp_page_table, &entry->hash_elem) == NULL);
}

struct page_entry *find_page_entry(struct hash *supp_page_table, void *vaddr) {
    struct page_entry temp;
    temp.vaddr = vaddr;
    struct hash_elem *e = hash_find(supp_page_table, &temp.hash_elem);

    if (e != NULL) {
        return hash_entry(e, struct page_entry, hash_elem);
    } else {
        return NULL;
    }

}
void remove_page_entry(struct hash *supp_page_table, void *vaddr) {

    struct page_entry temp;
    temp.vaddr = vaddr;
    struct hash_elem *e = hash_delete(supp_page_table, &temp.hash_elem);

    if (e != NULL) {
        struct page_entry *entry = hash_entry(e, struct page_entry, hash_elem);
        free(entry);
    }

}
void supp_page_table_destroy(struct hash *supp_page_table) {

    struct hash_iterator it;
    hash_first(&it, supp_page_table);

    while (hash_next(&it)) {
        struct page_entry *entry = hash_entry(hash_cur(&it), struct page_entry, hash_elem);
        free(entry);
    }

    hash_destroy(supp_page_table, NULL);

}

