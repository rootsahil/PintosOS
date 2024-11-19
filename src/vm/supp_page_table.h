//
// Created by sr1923 on 18/11/24.
//

#ifndef PINTOS_21_SUPP_PAGE_TABLE_H
#define PINTOS_21_SUPP_PAGE_TABLE_H

#include "filesys/file.h"
#include "lib/kernel/hash.h"

enum page_source {

    FILE,
    ZERO,
    SWAP

};

struct page_entry {

    void *vaddr;
    enum page_source source;
    bool writable;
    struct hash_elem hash_elem;

    union {
        struct {
            struct file *file;
            off_t offset;
            size_t read_bytes;
            size_t zero_bytes;
        } file_data;

        struct {
            size_t swap_slot_id;
        } swap_data;
    } data;

};

unsigned page_hash(const struct hash_elem *e, void *aux UNUSED);
bool page_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED);
void supp_page_table_init(struct hash *supp_page_table);

bool add_page_entry(struct hash *supp_page_table, struct page_entry *entry);
struct page_entry *find_page_entry(struct hash *supp_page_table, void *vaddr);
void remove_page_entry(struct hash *supp_page_table, void *vaddr);
void supp_page_table_destroy(struct hash *supp_page_table);

#endif //PINTOS_21_SUPP_PAGE_TABLE_H
