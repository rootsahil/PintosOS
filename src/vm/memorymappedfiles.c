#include "memorymappedfiles.h"
#include "threads/palloc.h"
#include "threads/malloc.h" 
#include "threads/synch.h"
#include "hash.h"
#include "filesys/file.h"
#include "spt.h"

/* memory mapped file hash function */
static unsigned mmap_hash_func(const struct hash_elem *e, void *aux UNUSED) {
    struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);
    return hash_int(entry->mapping_id);
}

/* memory mapped file comparison function */
static bool mmap_less_func(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    struct mmap_entry *entry_a = hash_entry(a, struct mmap_entry, hash_elem);
    struct mmap_entry *entry_b = hash_entry(b, struct mmap_entry, hash_elem);
    return entry_a->mapping_id < entry_b->mapping_id;
}

/* initialises the memory mapped file table */
void mmap_table_init(struct thread *t){
    ASSERT(hash_init(&t->mmap_table, mmap_hash_func, mmap_less_func, NULL));
}

/* inserts a new memory mapped file entry into the table */
struct mmap_entry *mmap_insert(struct thread *t, mapid_t mapping_id, struct file *file, void *vaddr, size_t length) {
    struct mmap_entry *entry = malloc(sizeof(struct mmap_entry));
    ASSERT (entry);

    entry->mapping_id = mapping_id;
    entry->file = file;
    entry->vaddr = vaddr;
    entry->length = length;

    struct hash_elem *result = hash_insert(&t->mmap_table, &entry->hash_elem);
    if (result != NULL) {
        free(entry);
        return NULL;
    }

    return entry;
}

/* looks up a memory mapped file entry, given mapping id*/
struct mmap_entry *mmap_lookup(struct thread *t, mapid_t mapping_id) {
    struct mmap_entry temp;
    temp.mapping_id = mapping_id;
    struct hash_elem *e = hash_find(&t->mmap_table, &temp.hash_elem);
    return e ? hash_entry(e, struct mmap_entry, hash_elem) : NULL;
}

/* removes and cleans up a memory mapped file entry, given mapping id*/
void mmap_remove(struct thread *t, mapid_t mapping_id) {
    struct mmap_entry temp;
    temp.mapping_id = mapping_id;

    struct hash_elem *e = hash_delete(&t->mmap_table, &temp.hash_elem);
    if (e != NULL) {
        struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);

        // Clean up resources

        file_close(entry->file);        
        free(entry);
    }
}

/* destructor for mmp_table_destroy */
void mmap_entry_destroy_func(struct hash_elem *e, void *aux UNUSED) {
    struct thread *t = thread_current();
    struct mmap_entry *entry = hash_entry(e, struct mmap_entry, hash_elem);

    ASSERT (entry);
    for (void *current_addr = entry->vaddr; current_addr < entry->vaddr + entry->length; current_addr += PGSIZE) {
            struct spte *spte = spt_lookup(t, current_addr);
              // we check for a dirty write - if theres a dirty write then we write back to the file
              if (pagedir_is_dirty(t->pagedir, spte->upage) && spte->type == PAGE_FILE) {
                  file_write_at(SPTE_FILE(spte, file), spte->upage, SPTE_FILE(spte, read_bytes), SPTE_FILE(spte, offset));
              }
        }
    
    file_close(entry->file);
    free(entry);
}

/* cleans up and destroys entire memory mapped file table */
void mmap_table_destroy(struct thread *t) {
    hash_destroy(&t->mmap_table, mmap_entry_destroy_func);
}
