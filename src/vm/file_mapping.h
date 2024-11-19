//
// Created by sr1923 on 19/11/24.
//

#ifndef PINTOS_21_FILE_MAPPING_H
#define PINTOS_21_FILE_MAPPING_H

#include "filesys/file.h"
#include "lib/kernel/hash.h"

typedef int mapid_t;
#define MAPID_START 2

struct file_mapping {

    struct file *file;
    void *vaddr;
    off_t offset;
    size_t length;
    bool writeable;
    int ref_count;
    mapid_t mapid;
    struct hash_elem hash_elem;

};

unsigned file_mapping_hash(const struct hash_elem *e, void *aux);
bool file_mapping_less(const struct hash_elem *a, const struct hash_elem *b, void *aux);
void file_mapping_table_init(struct hash *file_mapping_table);
bool add_file_mapping(struct hash *file_mapping_table, struct file_mapping *mapping);
struct file_mapping *find_file_mapping(struct hash *file_mapping_table, mapid_t mapid);
void remove_file_mapping(struct hash *file_mapping_table, mapid_t mapid);
void file_mapping_table_destroy(struct hash *file_mapping_table);

#endif //PINTOS_21_FILE_MAPPING_H
