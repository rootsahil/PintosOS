//
// Created by sr1923 on 20/11/24
//

#include "vm/spt.h"
#include "lib/kernel/hash.h"
#include "threads/malloc.h"
#include "userprog/exception.h"

static void spte_destructor(struct hash_elem *e, void *aux UNUSED);

static unsigned spte_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct spte *entry = hash_entry(e, struct spte, hash_elem);
    return hash_bytes(&entry->upage, sizeof(entry->upage));
}

bool spte_less(const struct hash_elem *a, const struct hash_elem *b, void *aux UNUSED) {
    const struct spte *entry_a = hash_entry(a, struct spte, hash_elem);
    const struct spte *entry_b = hash_entry(b, struct spte, hash_elem);
    return entry_a->upage < entry_b->upage;
}

void spt_init(struct thread *t) {
    hash_init(&t->spt, spte_hash, spte_less, NULL);
}

void spt_insert(struct thread *t, struct spte *spte) 
{
    ASSERT(spte);
    ASSERT(pg_ofs(spte->upage) == 0);
    // Insert into hash table
    struct hash_elem *result = hash_insert(&t->spt, &spte->hash_elem);
}

struct spte *spt_lookup(struct thread *t, void *vaddr) {
    struct spte temp;
    temp.upage = pg_round_down(vaddr);

    struct hash_elem *e = hash_find(&t->spt, &temp.hash_elem);
    return e ? hash_entry(e, struct spte, hash_elem) : NULL;
}

void spt_delete(struct thread *t, void *vaddr) {
    struct spte temp;
    temp.upage = pg_round_down(vaddr);
    struct hash_elem *e = hash_delete(&t->spt, &temp.hash_elem);
    if (e) {
        struct spte *entry = hash_entry(e, struct spte, hash_elem);
        free(entry);
    }
}


void spt_destroy(struct thread *t) {
    hash_destroy(&t->spt, spte_destructor);
}

static void spte_destructor(struct hash_elem *e, void *aux UNUSED) {
    struct spte *entry = hash_entry(e, struct spte, hash_elem);
    // printf("Removing entry: %x for thread: %s\n", entry, thread_current()->name);
    if (entry->type == PAGE_SWAP){
        swap_drop(SPTE_SWAP(entry));
    }
    ASSERT (entry);
    free(entry);
}
// Helper for creating new entries
// Upage is the page-aligned virtual address that we will allocate a frame for
// vaddr is the actual virtual address
struct spte *
spt_create_file_entry(void *vaddr, struct file *file, off_t ofs, 
                      size_t read_bytes, size_t zero_bytes, bool writable) {
    struct spte *spte = malloc(sizeof(struct spte));
    printf("Create spte: %x, %x\n", spte, vaddr);
    if (spte == NULL) return NULL;
    
    spte->upage = pg_round_down(vaddr);
    spte->vaddr = vaddr;
    spte->type = PAGE_FILE;
    spte->writable = writable;
    SPTE_FILE(spte, file)= file;
    SPTE_FILE(spte, offset) = ofs;
    SPTE_FILE(spte, read_bytes) = read_bytes;
    SPTE_FILE(spte, zero_bytes) = zero_bytes;
    return spte;
}

struct spte *
spt_create_swap_entry(void *vaddr, size_t swap_slot) {
    struct spte *spte = malloc(sizeof (struct spte));
    printf("Create spte: %x, %x\n", spte, vaddr);
    if (vaddr == 0xbffff000) {
        printf("Creating swap entry for stack\n");
    }
    if (spte == NULL) return NULL;
    
    spte->upage = pg_round_down(vaddr);
    spte->vaddr = vaddr;
    spte->type = PAGE_SWAP;
    SPTE_SWAP(spte) = swap_slot;
    return spte;
}



#include "spt.h"
