//
// Created by sahil on 05/11/2024.
//

#include "fd_table.h"
#include "lib/kernel/hash.h"
#include <stdlib.h>

// Define a static hash table to store fd-file mappings
static struct hash fd_table;

// Hash function to generate a hash value for an fd
static unsigned fd_hash(const struct hash_elem *e, void *aux) {
    struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
    return hash_int(entry->fd);  // Simple integer hash based on fd
}

// Comparison function for ordering entries by fd
static bool fd_less(const struct hash_elem *a, const struct hash_elem *b, void *aux) {
    struct fd_entry *entry_a = hash_entry(a, struct fd_entry, hash_elem);
    struct fd_entry *entry_b = hash_entry(b, struct fd_entry, hash_elem);
    return entry_a->fd < entry_b->fd;
}

// Initialize the FD table
void fd_table_init(void) {
    hash_init(&fd_table, fd_hash, fd_less, NULL);
}

// Insert a new fd-file mapping
void fd_table_insert(int fd, struct file *file) {
    struct fd_entry *entry = malloc(sizeof(struct fd_entry));
    if (entry != NULL) {
        entry->fd = fd;
        entry->file = file;
        hash_insert(&fd_table, &entry->hash_elem);
    }
}

// Find the file pointer for a given fd
struct file *fd_table_find(int fd) {
    struct fd_entry temp_entry;
    temp_entry.fd = fd;  // Set the key we're searching for
    struct hash_elem *e = hash_find(&fd_table, &temp_entry.hash_elem);
    if (e != NULL) {
        struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
        return entry->file;  // Return the file pointer if found
    }
    return NULL;  // Return NULL if the fd is not found
}

// Delete a fd-file mapping by fd
void fd_table_delete(int fd) {

    struct fd_entry temp_entry;
    temp_entry.fd = fd;
    struct hash_elem *e = hash_delete(&fd_table, &temp_entry.hash_elem);
    if (e != NULL) {
        struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
        free(entry);  // Free the memory associated with the entry
    }

}

// Destroy the entire FD table and free all entries
void fd_table_destroy(void) {

    struct hash_iterator it;
    hash_first(&it, &fd_table);
    while (hash_next(&it)) {
        struct fd_entry *entry = hash_entry(hash_cur(&it), struct fd_entry, hash_elem);
        free(entry);  // Free each entry in the hash table
    }
    hash_clear(&fd_table, NULL);  // Clear the hash table

}