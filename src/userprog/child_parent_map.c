//
// Created by sahil on 05/11/2024.
//

/*

This hashmap will allow you to:

- insert a mapping of a child thread ID to its parent
  thread ID.
- find a parent thread ID given a child thread ID
- delete an entry when it's no longer needed, which is useful
  for cleaning up after a child thread has exited.

 */

#include "userprog/child_parent_map.h"
#include "lib/kernel/hash.h"
#include <debug.h>
#include <stdlib.h>

static struct hash child_parent_map;

static unsigned child_parent_hash(const struct hash_elem *e, void *aux) {

    struct child_parent_entry *entry = hash_entry(e, struct child_parent_entry, hash_elem);
    return hash_int(hash_int(entry->child_id));

}

static bool child_parent_less(const struct hash_elem *elem_x, const struct hash_elem *elem_y, void *aux) {

    struct child_parent_entry *x = hash_entry(elem_x, struct child_parent_entry, hash_elem);
    struct child_parent_entry *y = hash_entry(elem_y, struct child_parent_entry, hash_elem);
    return x->child_id < y ->child_id;

}
void child_parent_map_init(void) {
    hash_init(&child_parent_map, child_parent_hash, child_parent_less, NULL);
}

void child_parent_map_insert(tid_t child_id, tid_t parent_id) {

    struct child_parent_entry *entry = malloc(sizeof(struct child_parent_entry));
    ASSERT (entry); // If malloc fails, crash the whole system
	
    entry->child_id = child_id;
    entry->parent_id = parent_id;
    entry->child_has_loaded = false;
    entry->child_is_terminated_by_kernel = false;
    entry->child_has_waited = false;
    entry->child_exit_status = 0; 
    entry->child_has_exited = false;
    sema_init(&entry->load_sema, 0);
    sema_init(&entry->wait_sema, 0);

    
    hash_insert(&child_parent_map, &entry->hash_elem);

	
}

struct child_parent_entry* child_parent_map_find(tid_t child_id) {

    //We create a temp entry so that we can perform the hash lookup
    struct child_parent_entry temp_entry;
    temp_entry.child_id = child_id;

    //Hash find takes in a pointer to the hash table as welll as a pointer to the element we're lookin for, and returns a pointer to matching element.
    struct hash_elem *e = hash_find(&child_parent_map, &temp_entry.hash_elem);

    if (e != NULL) {
        struct child_parent_entry *entry = hash_entry(e, struct child_parent_entry, hash_elem);
        return entry;
    }

    return NULL; // Error indicator if not found
}

void child_parent_map_delete(tid_t child_id) {

    struct child_parent_entry temp_entry;
    temp_entry.child_id = child_id;


    // Hash delete func removes an element frm the hashtable and returns it if its exists, or NULL.
    struct hash_elem *e = hash_delete(&child_parent_map, &temp_entry.hash_elem);

    if (e != NULL) {
        struct child_parent_entry *entry = hash_entry(e, struct child_parent_entry, hash_elem);
        // We are responsible for freeing up the memory
        free(entry);
    }

}


static struct child{
    tid_t child_id;
    struct list_elem elem;
};
void parent_tidy(tid_t parent_id){

    // Loop through all entries to get children
    struct list children;
    list_init(&children);

    struct hash_iterator cur;
    hash_first(&cur, &child_parent_map);
    struct hash_elem *e;
    while ((e = hash_next(&cur)) != NULL){
        struct child_parent_entry *entry = hash_entry(e, struct child_parent_entry, hash_elem);
        if (entry->parent_id == parent_id){
            struct child *child = malloc(sizeof(struct child));
            if (child != NULL){
                child->child_id = entry->child_id;
            list_push_back(&children, &child->elem);
            }
        }
    }
    // Loop through children and delete entries
    struct list_elem *i;
    for (i = list_begin(&children); i != list_end(&children); i = list_next(i)){
        struct child *item = list_entry(i, struct child, elem);
        child_parent_map_delete(item->child_id);
        free(item);
    }
}

static void child_map_destructor(struct hash_elem *e, void *aux UNUSED){
    struct child_parent_entry *entry = hash_entry(e, struct child_parent_entry, hash_elem);
    free(entry);
}
// Destroys the whole map, and frees up all the entries
void child_parent_map_destroy(void) {
    // It is used to traverse each element in hash table
    struct hash_iterator it;
    // It needs to point to first element in hash table
    hash_first(&it, &child_parent_map);

    while (hash_next(&it)) {
        struct child_parent_entry *entry = hash_entry(hash_cur(&it), struct child_parent_entry, hash_elem);
        free(entry);
    }
    //After freeing up all entries we need to reset the hash table itself
    hash_clear(&child_parent_map, NULL);

}