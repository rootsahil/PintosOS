#include "vm/frametable.h"
#include <hash.h>
#include <debug.h>
#include <string.h>
#include "threads/malloc.h"
#include "vm/filemap.h"

static unsigned
fme_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct fme *entry = hash_entry(e, struct file_entry, hash_elem);
    return hash_int(entry->offset);
}

static bool 
fme_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct fme *entry_a = hash_entry(a, struct file_entry, hash_elem);
    const struct fme *entry_b = hash_entry(b, struct file_entry, hash_elem);
    return entry_a->offset < entry_b->offset;
}

/* fm hash function */
static unsigned
file_hash_(const struct hash_elem *e, void *aux UNUSED) {
    const struct file_entry *entry = hash_entry(e, struct file_entry, hash_elem);
    return file_hash(entry->file);
}

/* fm comparison function */
static bool
file_less_(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct file_entry *entry_a = hash_entry(a, struct file_entry, hash_elem);
    const struct file_entry *entry_b = hash_entry(b, struct file_entry, hash_elem);
    return entry_a->file < entry_b->file;
}

/* initialise fm table */
void fm_table_init(void) {
    hash_init(&fm_table.table, file_hash_, file_less_, NULL);
    lock_init(&fm_table.lock);
}

/* returns fm entry, given file and offset */
struct fme *fm_table_lookup(struct file *file, off_t offset) {
    lock_acquire(&fm_table.lock);

    // Look up file_entry
    struct file_entry temp;
    struct hash_elem *e;
    temp.file = file;
    e = hash_find(&fm_table.table, &temp.hash_elem);
    if (e == NULL) {
        lock_release(&fm_table.lock);
        return NULL;
    }
    // Look up fme_entry
    struct file_entry *file_entry = hash_entry(e, struct file_entry, hash_elem);
    struct fme temp_fme;
    temp_fme.offset = offset;
    e = hash_find(&file_entry->offset_table, &temp_fme.hash_elem);
    lock_release(&fm_table.lock);

    return e ? hash_entry(e, struct fme, hash_elem) : NULL;
}

/* creates an FME and inserts it into the fm table, returns the entry */
struct fme *fm_table_insert(struct file *file, off_t offset, void *frame){
    lock_acquire(&fm_table.lock);

    struct file_entry *file_entry = malloc(sizeof(struct file_entry));
    ASSERT (file_entry);
    // Insert the file entry in to fm_table
    file_entry->file = file;
    file_entry->offset_table_is_initialised = false;
    struct hash_elem *elem = hash_insert(&fm_table.table, &file_entry->hash_elem);
    
    /* Check if file_entry already exists */
    if (elem != NULL){
        free(file_entry);
        file_entry = hash_entry(elem, struct file_entry, hash_elem);
    }
    // printf("inserting fme, file_entry:%x, file: %x, offset: %i\n", file_entry, file, offset);
    if (!file_entry->offset_table_is_initialised) {
        hash_init(&file_entry->offset_table, fme_hash, fme_less, NULL);
        file_entry->offset_table_is_initialised = true;
    }

    // Insert the FME in to the offset table
    struct fme *fme = malloc(sizeof(struct fme));
    fme->offset = offset;
    fme->frame_addr = frame;
    fme->ref_count = 1;
    fme->file = file;
    
    struct hash_elem *e = hash_insert(&file_entry->offset_table, &fme->hash_elem);

    lock_release(&fm_table.lock);

    return e ? hash_entry(e, struct fme, hash_elem) : NULL;
}

/* removes an FME from the fm table, given file and offset */
void fm_table_remove(struct file *file, off_t offset) {
    struct fme *entry = fm_table_lookup(file, offset);
    if (entry == NULL) {
        return;
    }

    lock_acquire(&fm_table.lock);
    hash_delete(&fm_table.table, &entry->hash_elem);
    lock_release(&fm_table.lock);

    free(entry);
}

/* Increments the reference count of an FME. */
void fm_table_increment_ref(struct fme *entry) {
    ASSERT(entry != NULL);
    lock_acquire(&fm_table.lock);
    entry->ref_count++;
    lock_release(&fm_table.lock);
}

/* Decrements the reference count of an FME. */
void fm_table_decrement_ref(struct fme *entry) {
    ASSERT(entry != NULL);
    lock_acquire(&fm_table.lock);
    entry->ref_count--;
    if (entry->ref_count == 0) {
        hash_delete(&fm_table.table, &entry->hash_elem);
        frame_free(entry->frame_addr);
        free(entry);
    }
    lock_release(&fm_table.lock);
}
