//
// Created by sr1923 on 20/11/24.
//
#include "memorymappedfiles.h"
#include "threads/palloc.h"
#include "threads/malloc.h" 
#include "threads/synch.h"
#include "hash.h"
#include "filesys/file.h"


// struct mmap_entry {
//     mapid_t mapping_id;     // Unique ID for this mapping.
//     struct file *file;      // File backing this mapping.
//     void *start_addr;       // Start of the mapped region in virtual memory.
//     size_t length;          // Length of the mapping in bytes.
    
//     struct list_elem elem;  // TODO: figure out why i was using this? 


//     struct hash_elem hash_elem; // Hash table element for mmap table.
// };

unsigned mmap_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);
    return hash_int(entry->mapping_id);
}

bool mmap_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    struct mmap_entry *entry_a = hash_entry(a, struct mmap_entry, hash_elem);
    struct mmap_entry *entry_b = hash_entry(b, struct mmap_entry, hash_elem);
    return entry_a->mapping_id < entry_b->mapping_id;
}

struct mmap_entry *mmap_insert(struct hash *mmap_table, mapid_t mapping_id, struct file *file, void *addr, size_t length) {
    struct mmap_entry *entry = malloc(sizeof(struct mmap_entry));
    if (!entry) return NULL;

    entry->mapping_id = mapping_id;
    entry->file = file;
    entry->start_addr = addr;
    entry->length = length;

    struct hash_elem *result = hash_insert(mmap_table, &entry->hash_elem);
    if (result != NULL) {
        free(entry);
        return NULL;
    }

    return entry;
}

void mmap_remove_by_id(struct hash *mmap_table, mapid_t mapping_id) {
    struct mmap_entry temp = {.mapping_id = mapping_id};
    struct hash_elem *e = hash_delete(mmap_table, &temp.hash_elem);
    if (e != NULL) {
        struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);
        file_close(entry->file);
        free(entry);
    }
}

struct mmap_entry *mmap_lookup(struct thread *t, mapid_t mapping_id) {
    struct mmap_entry temp;
    temp.mapping_id = mapping_id;
    struct hash_elem *e = hash_find(&t->mmap_table_, &temp.hash_elem);
    return e ? hash_entry(e, struct mmap_entry, hash_elem) : NULL;
}

void mmap_remove(struct thread *t, mapid_t mapping_id) {
    struct mmap_entry temp;
    temp.mapping_id = mapping_id;

    struct hash_elem *e = hash_delete(&t->mmap_table_, &temp.hash_elem);
    if (e != NULL) {
        struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);

        // Clean up resources
        file_close(entry->file);
        free(entry);
    }
}

void mmap_entry_destroy_func(struct hash_elem *e, void *aux UNUSED) {
    struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);
    file_close(entry->file);
    free(entry);
}

void mmap_table_destroy(struct thread *t) {
    hash_destroy(&t->mmap_table_, mmap_entry_destroy_func);
}
