//
// Created by sahil on 05/11/2024.
//

#include "tid_thread_map.h"
#include "lib/kernel/hash.h"
#include <stdlib.h>

// Define static hash table for tid-to-thread mappings
static struct hash tid_thread_map;

// Hash function to generate the hash value for a tid
static unsigned tid_thread_hash(const struct hash_elem *e, void *aux) {

    struct tid_thread_entry *entry = hash_entry(e, struct tid_thread_entry, hash_elem);
    return hash_int(entry->tid);

}

// Comparison function for ordering entries by tid
static bool tid_thread_less(const struct hash_elem *a, const struct hash_elem *b, void *aux) {

    struct tid_thread_entry *entry_a = hash_entry(a, struct tid_thread_entry, hash_elem);
    struct tid_thread_entry *entry_b = hash_entry(b, struct tid_thread_entry, hash_elem);
    return entry_a->tid < entry_b->tid;

}

// Initialize the tid-to-thread map
void tid_thread_map_init(void) {

    hash_init(&tid_thread_map, tid_thread_hash, tid_thread_less, NULL);

}

// Insert a new tid-to-thread mapping
void tid_thread_map_insert(tid_t tid, struct thread *t) {

    struct tid_thread_entry *entry = malloc(sizeof(struct tid_thread_entry));

    if (entry != NULL) {
        entry->tid = tid;
        entry->t = t;
        hash_insert(&tid_thread_map, &entry->hash_elem);
    } else {
		PANIC("fAILED to allocate memory for tid-thread entry");
	}

}

// Find the thread pointer for a given tid
struct thread *tid_thread_map_find(tid_t tid) {

    struct tid_thread_entry temp_entry;
    temp_entry.tid = tid;
    struct hash_elem *e = hash_find(&tid_thread_map, &temp_entry.hash_elem);
    if (e != NULL) {
        struct tid_thread_entry *entry = hash_entry(e, struct tid_thread_entry, hash_elem);
        return entry->t;
    }
    return NULL;

}

// Delete a tid-to-thread mapping by tid
void tid_thread_map_delete(tid_t tid) {

    struct tid_thread_entry temp_entry;
    temp_entry.tid = tid;
    struct hash_elem *e = hash_delete(&tid_thread_map, &temp_entry.hash_elem);
    if (e != NULL) {
        struct tid_thread_entry *entry = hash_entry(e, struct tid_thread_entry, hash_elem);
        palloc_free_page(entry);
    }

}

// Destroy the entire tid-to-thread map and free all entries
void tid_thread_map_destroy(void) {

    struct hash_iterator it;
    hash_first(&it, &tid_thread_map);
    while (hash_next(&it)) {
        struct tid_thread_entry *entry = hash_entry(hash_cur(&it), struct tid_thread_entry, hash_elem);
        free(entry);
    }

    hash_clear(&tid_thread_map, NULL);
}