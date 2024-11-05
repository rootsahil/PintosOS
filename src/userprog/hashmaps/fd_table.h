//
// Created by sahil on 05/11/2024.
//

#ifndef FD_TABLE_H
#define FD_TABLE_H

#include "filesys/file.h"
#include "lib/kernel/hash.h"

// Structure representing a single entry in the FD table
struct fd_entry {
    int fd;                      // File descriptor (key)
    struct file *file;           // Pointer to the file structure (value)
    struct hash_elem hash_elem;  // Hash element for hash table integration
};

// Initialize the FD table
void fd_table_init(void);

// Insert a new fd-file mapping
void fd_table_insert(int fd, struct file *file);

// Find the file pointer associated with a given fd
struct file *fd_table_find(int fd);

// Delete the fd-file mapping for a given fd
void fd_table_delete(int fd);

// Destroy the entire FD table and free all entries
void fd_table_destroy(void);

#endif //FD_TABLE_H
