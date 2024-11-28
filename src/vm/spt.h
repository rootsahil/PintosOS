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
#define SPTE_FILE(spte, field) ((spte)->data.file.field)
#define SPTE_SWAP(spte) ((spte)->data.swap.swap_slot)

enum page_type {
    PAGE_FILE,
    PAGE_SWAP,
    PAGE_ZERO,
    PAGE_SEGMENT,
    PAGE_MEMORY
};

// spt.h
struct spte {
    void *upage;                    // Page-aligned virtual address
    void *vaddr;                   // Virtual address
    enum page_type type;            // Type of page (FILE, SWAP, etc)
    bool writable;                  // Whether page is writable
    struct hash_elem hash_elem;     // Hash table element
    bool is_in_memory;             // Whether page is in memory
    bool is_in_swap;               // Whether page is in swap
    union {
        struct {
            struct file *file;
            off_t offset;
            size_t read_bytes;
            size_t zero_bytes;
            mapid_t mid;            // Only used if memory mapped
        } file;                     // For FILE and MMAP types
        
        struct {
            size_t swap_slot;
        } swap;                     // For SWAP type
    } data;
};


void spt_init(struct thread *t);

void spt_insert(struct thread *t, struct spte *spte);

struct spte *spt_lookup(struct thread *t, void *vaddr);

void spt_delete(struct thread *t, void *vaddr);
void spt_destroy(struct thread *t);

struct spte *
spt_create_file_entry(void *vaddr, struct file *file, off_t ofs, 
                      size_t read_bytes, size_t zero_bytes, bool writable) ;
struct spte *
spt_create_swap_entry(void *vaddr, size_t swap_slot);
#endif //PINTOS_21TASK3_SPT_H
