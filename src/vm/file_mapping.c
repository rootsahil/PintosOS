//
// Created by sr1923 on 19/11/24.
//

//idiomatic in nature

unsigned file_mapping_hash(const struct hash_elem *e, void *aux) {
    const struct file_mapping *mapping = hash_entry(e, struct file_mapping, hash_elem);
    return hash_bytes(&mapping->vaddr, sizeof mapping->vaddr);
}

bool file_mapping_less(const struct hash_elem *a, const struct hash_elem *b, void *aux) {
    const struct file_mapping *mapping_a = hash_entry(a, struct file_mapping, hash_elem);
    const struct file_mapping *mapping_b = hash_entry(b, struct file_mapping, hash_elem);
    return mapping_a->vaddr < mapping_b->vaddr;
}
void file_mapping_table_init(struct hash *file_mapping_table) {
    hash_init(file_mapping_table, file_mapping_hash, file_mapping_less, NULL);
}
bool add_file_mapping(struct hash *file_mapping_table, struct file_mapping *mapping) {
    return (hash_insert(file_mapping_table, &mapping->hash_elem) == NULL);
}
struct file_mapping *find_file_mapping(struct hash *file_mapping_table, mapid_t mapid) {
    struct file_mapping temp;
    temp.mapid = mapid;
    struct hash_elem *e = hash_find(file_mapping_table, &temp.hash_elem);
    return e ? hash_entry(e, struct file_mapping, hash_elem) : NULL;
}

void remove_file_mapping(struct hash *file_mapping_table, mapid_t mapid) {
    struct file_mapping *mapping = find_file_mapping(file_mapping_table, mapid);
    if (mapping != NULL) {
        hash_delete(file_mapping_table, &mapping->hash_elem);
        file_close(mapping->file);
        free(mapping);
    }
}
void file_mapping_table_destroy(struct hash *file_mapping_table) {
    struct hash_iterator i;
    hash_first(&i, file_mapping_table);
    while (hash_next(&i)) {
        struct file_mapping *mapping = hash_entry(hash_cur(&i), struct file_mapping, hash_elem);
        file_close(mapping->file);
        free(mapping);
    }
    hash_destroy(file_mapping_table, NULL);
}