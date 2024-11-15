//
// Created by sahil on 05/11/2024.
//

#ifndef FD_TABLE_H
#define FD_TABLE_H

#include "filesys/file.h"
#include "lib/kernel/hash.h"
#include "threads/thread.h"
#include <stdlib.h>

// Structure representing a single entry in the FD table
struct fd_entry {
    int fd;                      // File descriptor (key)
    struct file *file;           // Pointer to the file structure (value)
    struct hash_elem hash_elem;  // Hash element for hash table integration
};

// Initializes the FD table in the given thread structure
void fd_table_init(struct thread *t);

// Inserts a new fd-file mapping into the thread's FD table
int fd_table_insert(struct thread *t, struct file *file);

// Finds the file pointer associated with a given fd in the thread's FD table
struct file *fd_table_find(struct thread *t, int fd);

// Deletes the fd-file mapping for a given fd in the thread's FD table
void fd_table_delete(struct thread *t, int fd);

// Destroys the entire FD table for the given thread, freeing all entries
void fd_table_destroy(struct thread *t);

#endif /* FD_TABLE_H */
