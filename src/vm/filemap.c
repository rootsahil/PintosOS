#include "vm/frametable.h"
#include <hash.h>
#include <debug.h>
#include <string.h>
#include "threads/malloc.h"
#include "vm/filemap.h"

// /* Global FM Table instance. */
// struct fm_table fm_table;


static unsigned
fme_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct fme *entry = hash_entry(e, struct fme, hash_elem);
    return hash_int(file_hash(entry->file) * entry->offset);
}

static bool
fme_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct fme *entry_a = hash_entry(a, struct fme, hash_elem);
    const struct fme *entry_b = hash_entry(b, struct fme, hash_elem);
    return hash_int(file_hash(entry_a->file) * entry_a->offset) < hash_int(file_hash(entry_b->file) * entry_b->offset);
}


void
fm_table_init(void) {
    hash_init(&fm_table.table, fme_hash, fme_less, NULL);
    lock_init(&fm_table.lock);
}


struct fme *
fm_table_lookup(struct file *file, off_t offset) {
    struct fme temp;
    struct hash_elem *e;
    temp.file = file ;
    temp.offset = offset;
    lock_acquire(&fm_table.lock);
    e = hash_find(&fm_table.table, &temp.hash_elem);
    lock_release(&fm_table.lock);

    return e ? hash_entry(e, struct fme, hash_elem) : NULL;
}


struct fme *
fm_table_insert(struct file *file, off_t offset, size_t read_bytes, size_t zero_bytes, void *frame) {
    struct fme *entry = malloc(sizeof(struct fme));
    if (entry == NULL) {
        PANIC("Out of memory: Cannot allocate FME");
    }

    entry->file = file;
    entry->offset = offset;
    entry->read_bytes = read_bytes;
    entry->zero_bytes = zero_bytes;
    entry->frame_addr = frame;
    entry->ref_count = 1;
    list_init(&entry->sharing_list);

    lock_acquire(&fm_table.lock);
    hash_insert(&fm_table.table, &entry->hash_elem);
    lock_release(&fm_table.lock);

    return entry;
}

/* Removes an FME from the FM Table. */
void
fm_table_remove(struct file *file, off_t offset) {
    struct fme *entry = fm_table_lookup(file, offset);
    if (entry == NULL) {
        return;
    }

    lock_acquire(&fm_table.lock);
    hash_delete(&fm_table.table, &entry->hash_elem);
    // struct list_elem *e;
    //  for (e = list_begin (&entry->sharing_list); e != list_end (&entry->sharing_list); e = list_remove (e))
    //  {
    //     struct thread *t = list_entry(e, struct thread, fmap_elem);
    //     pagedir_clear_page(t->pagedir, entry->upage);
    //  }
    lock_release(&fm_table.lock);

    free(entry);
}

/* Increments the reference count of an FME. */
void
fm_table_increment_ref(struct fme *entry) {
    ASSERT(entry != NULL);
    lock_acquire(&fm_table.lock);
    entry->ref_count++;
    lock_release(&fm_table.lock);
}

/* Decrements the reference count of an FME. */
void
fm_table_decrement_ref(struct fme *entry) {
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
