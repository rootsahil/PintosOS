//
// Created by sr1923 on 20/11/24.
//

#ifndef PINTOS_21TASK3_MEMORYMAPPEDFILES_H
#define PINTOS_21TASK3_MEMORYMAPPEDFILES_H

#include <hash.h>
#include "filesys/file.h"
#include "user/syscall.h"
#include "lib/kernel/hash.h"
#include "vm/memorymappedfiles.h"
#include "threads/thread.h"
#include "threads/synch.h"

/* Memory-mapped file entry. */
struct mmap_entry {
    mapid_t mapping_id;         // Unique ID for this mapping.
    struct file *file;          // File backing this mapping.
    void *vaddr;                // Starting virtual address of the mapping.
    size_t length;              // Length of the mapped region in bytes.
    struct hash_elem hash_elem; // Hash table element for mmap table.
};

/* Function declarations. */

/* Initializes the memory-mapped file table. */
void mmap_table_init(struct thread *t);

/* Inserts a new memory-mapped file entry into the table. */
struct mmap_entry *mmap_insert(struct thread *t, 
                               mapid_t mapping_id, 
                               struct file *file, 
                               void *addr, 
                               size_t length);

/* Looks up a memory-mapped file entry by mapping ID. */
struct mmap_entry *mmap_lookup(struct thread *t, mapid_t mapping_id);

/* Removes and cleans up a memory-mapped file entry by mapping ID. */
void mmap_remove(struct thread *t, mapid_t mapping_id);

/* Cleans up and destroys the entire memory-mapped file table. */
void mmap_table_destroy(struct thread *t);


#endif //PINTOS_21TASK3_MEMORYMAPPEDFILES_H
