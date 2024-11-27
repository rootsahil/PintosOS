//
// Created by sr1923 on 20/11/24.
//

#ifndef PINTOS_21TASK3_SPT_H
#define PINTOS_21TASK3_SPT_H

#include "lib/kernel/hash.h"
#include "filesys/file.h"
#include "threads/thread.h"
#include "userprog/exception.h"
#define PAGE_TYPES_SIZE 5
enum page_type {
    PAGE_FILE,
    PAGE_SWAP,
    PAGE_ZERO,
    PAGE_SEGMENT,
    PAGE_MEMORY
};

struct spte {
    void *upage;                     // User virtual address
    void *page;                      // page-aligned address
    enum page_type type;             // Type of page
    bool writable;                   // Is the page writable?
    bool is_in_memory;               // TODO: Remember to set this to false when we evict a frame
    bool is_in_swap;

    /* For memory mapped files */
    struct file *file;               // File backing the page (if the type of page is PAGE_FILE)
    off_t offset;                    // Offset in file
    size_t read_bytes;               // Bytes to read from file
    size_t zero_bytes;               // Bytes to zero

    size_t swap_slot;                // Swap slot id (if the type of PAGE is PAGE_SWAP)

    struct hash_elem hash_elem;      // Hash table element
};

void spt_init(struct thread *t);

bool spt_insert(struct thread *t, void *upage, enum page_type type, bool writable,
                struct file *file, off_t offset, size_t read_bytes, size_t zero_bytes, 
                size_t swap_slot);

struct spte *spt_lookup(struct thread *t, void *upage);

void spt_delete(struct thread *t, void *upage);
void spt_destroy(struct thread *t);

#endif //PINTOS_21TASK3_SPT_H
