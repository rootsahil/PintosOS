#ifndef FILEMAP_H
#define FILEMAP_H

#include <hash.h>
#include "filesys/file.h"
#include "threads/synch.h"

/* Global FM Table instance. */
struct fm_table fm_table;

struct fme {
    struct file *file;          // File backing this entry.
    off_t offset;               // File offset for the mapping.
    void *frame_addr;           // Physical frame address.
    int ref_count;              // Reference count for the frame.
    struct hash_elem hash_elem; // For hash table operations.
};


struct fm_table {
    struct hash table;       // Hash table to store FMEs.
    struct lock lock;        // Lock for synchronization.
};


void fm_table_init(void);                                                  // initialises fm table and its lock
struct fme *fm_table_lookup(struct file *file, off_t offset);              //returns rm entry, given file and offset
struct fme *fm_table_insert(struct file *file, off_t offset, void *frame); //creates and inserts an FME into fm table, returns entry
void fm_table_remove(struct file *file, off_t offset);                     //remove FME from fm table,given file and offset 
void fm_table_increment_ref(struct fme *entry);                            //increments reference count of an fme
void fm_table_decrement_ref(struct fme *entry);                            //decrements reference count of an fme

#endif /* VM_FM_TABLE_H */
