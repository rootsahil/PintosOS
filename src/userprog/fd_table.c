//
// Created by sahil on 05/11/2024.
//

#include "fd_table.h"
#include "lib/kernel/hash.h"
#include "threads/palloc.h"
#include <stddef.h>

// Hash function for an fd entry
static unsigned fd_hash(const struct hash_elem *e, void *aux) {

    struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
    return hash_int(entry->fd);  // Simple integer hash based on fd

}

// Comparison function for fd entries, used to order entries by fd
static bool fd_less(const struct hash_elem *a, const struct hash_elem *b, void *aux) {

    struct fd_entry *entry_a = hash_entry(a, struct fd_entry, hash_elem);
    struct fd_entry *entry_b = hash_entry(b, struct fd_entry, hash_elem);

    return entry_a->fd < entry_b->fd;
}

// Initializes the FD table in the given thread structure
void fd_table_init(struct thread *t) {

    hash_init(&t->fd_table, fd_hash, fd_less, NULL);
    t->next_fd = 2;  // Start FD numbering at 2 for new files since 0 and 1 taken

}

// Inserts a new fd-file mapping into the thread's FD table
int fd_table_insert(struct thread *t, struct file *file) {

    struct fd_entry *entry = malloc(sizeof(struct fd_entry));
    ASSERT (entry);
    entry->fd = t->next_fd++;
    entry->file = file;
    hash_insert(&t->fd_table, &entry->hash_elem);
    return entry->fd;
}

// Finds the file pointer associated with a given fd in the thread's FD table
struct file *fd_table_find(struct thread *t, int fd) {

    struct fd_entry temp_entry;

    temp_entry.fd = fd;  // Set the key we’re searching for

    struct hash_elem *e = hash_find(&t->fd_table, &temp_entry.hash_elem);

    if (e != NULL) {
        struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
        return entry->file;

    }

    return NULL;  // Return NULL if the fd is not found
}
// Deletes the fd-file mapping for a given fd in the thread's FD table
void fd_table_delete(struct thread *t, int fd) {

    struct fd_entry temp_entry;
    temp_entry.fd = fd;

    struct hash_elem *e = hash_delete(&t->fd_table, &temp_entry.hash_elem);

    if (e != NULL) {
        struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
        file_close(entry->file);   // Close the file
        free(entry);   // Free the memory associated with the entry
    }

}

static void fd_entry_destructor(struct hash_elem *e, void *aux) {
    struct fd_entry *entry = hash_entry(e, struct fd_entry, hash_elem);
    free(entry); 
}

// Destroys the entire FD table for the given thread, freeing all entries
void fd_table_destroy(struct thread *t) {
    struct hash_iterator it;
    hash_first(&it, &t->fd_table);

    while (hash_next(&it)) {
        struct fd_entry *entry = hash_entry(hash_cur(&it), struct fd_entry, hash_elem);
        file_close(entry->file);  // Close each open file
    }


    // TODO: implement a destructor for hash_destory
    hash_destroy(&t->fd_table, fd_entry_destructor);  // Clear the hash table itself
}
