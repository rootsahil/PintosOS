#ifndef FILEMAP_H
#define FILEMAP_H

#include <hash.h>
#include "filesys/file.h"
#include "threads/synch.h"

/* Global FM Table instance. */
struct fm_table fm_table; 

struct fme {
    struct file *file;          // File backing this entry.
    // mapid_t mid;                // Mapping ID.
    off_t offset;               // File offset for the mapping.
    size_t read_bytes;          // Bytes to read from the file.
    size_t zero_bytes;          // Bytes to zero after reading.
    void *frame_addr;           // Physical frame address.
    int ref_count;              // Reference count for the frame.
    struct hash_elem hash_elem; // For hash table operations.
    struct list sharing_list;  // List of threads sharing this frame.
};


struct fm_table {
    struct hash table;       // Hash table to store FMEs.
    struct lock lock;        // Lock for synchronization.
};


void fm_table_init(void);
struct fme *fm_table_lookup(struct file *file, off_t offset);
struct fme *fm_table_insert(struct file *file, off_t offset, size_t read_bytes, size_t zero_bytes, void *frame);
void fm_table_remove(struct file *file, off_t offset);
void fm_table_increment_ref(struct fme *entry);
void fm_table_decrement_ref(struct fme *entry);

#endif /* VM_FM_TABLE_H */
