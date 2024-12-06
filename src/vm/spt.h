#ifndef PINTOS_21TASK3_SPT_H
#define PINTOS_21TASK3_SPT_H

#include "lib/kernel/hash.h"
#include "filesys/file.h"
#include "threads/thread.h"
#include "userprog/exception.h"
#define PAGE_TYPES_SIZE 2
#define SPTE_FILE(spte, field) ((spte)->data.file.field)
#define SPTE_SWAP(spte) ((spte)->data.swap.swap_slot)

enum page_type { //enumeration for page type
    PAGE_FILE,
    PAGE_SWAP,
};
enum state { //enumeration for state 
    IS_IN_MEMORY,
    IS_IN_SWAP,
    IS_NOT_LOADED,

};

struct spte {
    void *upage;                    // Page-aligned virtual address
    void *vaddr;                   // Virtual address
    enum page_type type;            // Type of page (FILE, SWAP, etc)
    bool writable;                  // Whether page is writable
    struct hash_elem hash_elem;     // Hash table element
    bool is_data_segment;               // Whether page is part of a segment
    bool is_shared;
    enum state state; 
    union {
        struct {
            struct file *file;
            off_t offset;
            size_t read_bytes;
            size_t zero_bytes;
        } file;                     // For FILE and MMAP types
        
        struct {
            size_t swap_slot;
        } swap;                     // For SWAP type
    } data;
};


void spt_init(struct thread *t);                        //initialises t's spt
void spt_insert(struct thread *t, struct spte *spte);   //inserts spte into t's spt
struct spte *spt_lookup(struct thread *t, void *vaddr); //looks up spte for vaddr in t's spt
void spt_delete(struct thread *t, void *vaddr);         //deletes spte for vaddr in t's spt
void spt_destroy(struct thread *t);                     //destroys t's spt

//helpers for creating new entries
struct spte *spt_create_file_entry(void *vaddr, struct file *file, off_t ofs, 
                      size_t read_bytes, size_t zero_bytes, bool writable) ;
struct spte *spt_create_swap_entry(void *vaddr, size_t swap_slot);

#endif //PINTOS_21TASK3_SPT_H
