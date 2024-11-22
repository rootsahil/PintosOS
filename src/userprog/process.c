#include "userprog/process.h"
#include "vm/frametable.h"
#include "vm/spt.h"
#include "vm/filemap.h"
#include "devices/swap.h"
#include "vm/memorymappedfiles.h"
#include <stdlib.h>

/* Maps child id to parent id*/
struct hash child_to_parent;


static thread_func start_process NO_RETURN;
static bool load (const char *cmdline, void (**eip) (void), void **esp);
static void push (void **esp, unsigned size, void *value);
static void push_zeros(void **esp, unsigned size);

/* Starts a new thread running a user program loaded from
   FILENAME.  The new thread may be scheduled (and may even exit)
   before process_execute() returns.  Returns the new process's
   thread id, or TID_ERROR if the thread cannot be created. 

   Will return once the program ELF is loaded. 
   */
tid_t
process_execute (const char *file_name) 
{
  char *fn_copy;
  tid_t tid;
  /* Make a copy of FILE_NAME.
     Otherwise there's a race between the caller and load(). */
  fn_copy = malloc(strlen(file_name) + 1);
  if (fn_copy == NULL)
    return TID_ERROR;
  strlcpy (fn_copy, file_name, PGSIZE);
  
  int i;
  for (i=0; file_name[i] != ' ' && file_name[i] != '\0'; i++){
  }
  char program_name[i];
  for (int j = 0; j < i; j++) {
    program_name[j] = file_name[j];
  }
  program_name[i] = '\0'; 
  
  /* Create a new thread to execute FILE_NAME. 
    Start process will call strtok_r to obtain each space-separated word
    This will modify the string in place, ie fn_copy 
  */
  // thread_create will insert a child_parent entry
  tid = thread_create (program_name, PRI_DEFAULT, start_process, fn_copy);
  struct child_parent_entry *entry = child_parent_map_find(tid);

  if (tid == TID_ERROR){
    free (fn_copy); 
    return tid;
  }
  else 
  /* Wait until the thread has loaded the process's ELF */
    sema_down(&entry->load_sema);
  entry = child_parent_map_find(tid);
  if (entry == NULL || !entry->child_has_loaded)
    return TID_ERROR;

  // Create the child parent relationship
  return tid;
}
/* A thread function that loads a user process and starts it
   running. 
   Parses arguments from file_name_
   PRE: file_name_ is a pointer to an allocated page. 
*/
static void
start_process (void *file_name_)
{
  void *end_of_page = file_name_ + PGSIZE;
  char *file_name = file_name_;
  struct intr_frame if_;
  bool success;

  /* Initialize interrupt frame and load executable. */
  // Parse the program name

  char *save_ptr;
  char *program_name = strtok_r(file_name, " ", &save_ptr);
  memset (&if_, 0, sizeof if_);
  if_.gs = if_.fs = if_.es = if_.ds = if_.ss = SEL_UDSEG;
  if_.cs = SEL_UCSEG;
  if_.eflags = FLAG_IF | FLAG_MBS;

  /* Load also allocates a page for the stack . 
     Wakes load_sema up to indicate that the program has attempted loading.
  */
  success = load (program_name, &if_.eip, &if_.esp);
  struct child_parent_entry *entry = child_parent_map_find(thread_current()->tid);
  if (entry){
    entry->child_has_loaded = success;
    sema_up(&entry->load_sema);
  }
  // Parse arguments and push to stack. Stack should be allocated a page by now.
  void *esp = if_.esp; // Use char for 1 byte pointer arithmetic
 
  int capacity = 4;
  char **argv = malloc(capacity * sizeof(char*));
  int len = strlen(program_name) + 1;
  int total_length = len;
  int argc = 0;
  push(&esp, len, program_name);
  argv[argc] = esp;
  argc++;
  char *token = strtok_r (NULL, " ", &save_ptr);
  // fn_copy = [filename .... ]
  for (; token != NULL; token = strtok_r (NULL, " ", &save_ptr))
    {
      // push the tokens onto the stack;      
      int len = strlen(token) + 1;
      total_length += len;
      esp -= len;
        // Check for stack overflow
      if (PHYS_BASE - esp > PGSIZE) {
        free(argv);
        free(file_name);
        sys_exit(-1);
      }
      push(&esp, len, token);
      
      if (argc >= capacity){
        capacity *= 2;
        argv = realloc(argv, capacity * sizeof(char*));
      }

      argv[argc] = esp;
      argc++;
    }
   // At this point you can free filename as its not needed.
  free(file_name);

  /* Word-align to nearest 4 bytes */ 
  int padding = 4 - total_length % 4;
  
  /* 
    number of bytes = argc amount of arguments + value of argc +
     sentinel + return address 
  */
  int remaining_bytes = (argc+4) * sizeof(void*) + padding;
  if (PHYS_BASE - PGSIZE > esp - remaining_bytes){
    free(argv);
    sys_exit(-1);
  }
  push_zeros(&esp, padding);

  /* Add sentinel */
  push_zeros(&esp, sizeof(char*));

  /*
    Push addresses of each argument in reverse order
    argv currently stored as [argv[argc] ... argv[1] ,argv[0]]
  */
  for (int i = 0; i < argc; i++){
    push(&esp, sizeof(char*), &argv[argc - i - 1]);
  }
  free(argv);

 

  /* Push pointer to the start of arg_pointers in the stack */
  char **arg_pointers = (char**) (esp);
  push(&esp, sizeof(char**), &arg_pointers);

  /* Push argc */
  push(&esp, sizeof(int), &argc);

  /* push fake return address*/
  push_zeros(&esp, sizeof(void*));
  if_.esp = esp;


  /* Start the user process by simulating a return from an
     interrupt, implemented by intr_exit (in
     threads/intr-stubs.S).  Because intr_exit takes all of its
     arguments on the stack in the form of a `struct intr_frame',
     we just point the stack pointer (%esp) to our stack frame
     and jump to it. */
  asm volatile ("movl %0, %%esp; jmp intr_exit" : : "g" (&if_) : "memory");

  NOT_REACHED ();
}

/* Waits for thread TID to die and returns its exit status. 
 * If it was terminated by the kernel (i.e. killed due to an exception), 
 * returns -1.  
 * If TID is invalid or if it was not a child of the calling process, -- done
 * or if 
 * process_wait() has already been successfully called for the given TID, 
 * returns -1 immediately, without waiting.
 */
int
process_wait (tid_t child_tid) 
{
  struct thread *parent_thread = thread_current();
  struct child_parent_entry *entry = child_parent_map_find(child_tid);


  // Parent-child relationship is not valid
  if (entry == NULL || 
      entry->parent_id != parent_thread->tid) {
    return -1;
  }
  
  // Child has already exited
  if (entry->child_has_exited){
    int status = entry->child_exit_status;
    child_parent_map_delete(child_tid);
    return status;
  }

  // Process wait has already been called
  if (entry->child_has_waited){
    return -1;
  }

  // Child has not exited, but parent is waiting
  entry->child_has_waited = true;
  sema_down(&entry->wait_sema); 
  
  // Child has exited
  // Cleans up the entry and returns
  int child_exit_status = entry->child_exit_status;
  child_parent_map_delete(child_tid);
  return child_exit_status;

}

/* Free the current process's resources.
   Interrupts are disabled before entering process_exit. 
 */
void
process_exit (void)
{
  struct thread *cur = thread_current ();
  uint32_t *pd;
  struct child_parent_entry *entry = child_parent_map_find(cur->tid);

  if (cur->executable != NULL) {
    file_close(cur->executable);
  }

  if (entry){
    entry->child_has_exited = true;
    sema_up(&entry->wait_sema);
  }
  /*
    If the parent terminates before the child, the children should be cleaned up.
    Because process_wait can't ever be called anymore.
  */
  parent_tidy(cur);
  // Close all open files
  fd_table_destroy(cur);


  //question: is this called in the correct place?
  process_vm_leanup(cur);

  /* Destroy the current process's page directory and switch back
     to the kernel-only page directory. */
  pd = cur->pagedir;
  if (pd != NULL) 
    {
      /* Correct ordering here is crucial.  We must set
         cur->pagedir to NULL before switching page directories,
         so that a timer interrupt can't switch back to the
         process page directory.  We must activate the base page
         directory before destroying the process's page
         directory, or our active page directory will be one
         that's been freed (and cleared). */
      cur->pagedir = NULL;
      pagedir_activate (NULL);
      pagedir_destroy (pd);
    }

}

/* Sets up the CPU for running user code in the current
   thread.
   This function is called on every context switch. */
void
process_activate (void)
{
  struct thread *t = thread_current ();

  /* Activate thread's page tables. */
  pagedir_activate (t->pagedir);

  /* Set thread's kernel stack for use in processing
     interrupts. */
  tss_update ();
}

/* We load ELF binaries.  The following definitions are taken
   from the ELF specification, [ELF1], more-or-less verbatim.  */

/* ELF types.  See [ELF1] 1-2. */
typedef uint32_t Elf32_Word, Elf32_Addr, Elf32_Off;
typedef uint16_t Elf32_Half;

/* For use with ELF types in printf(). */
#define PE32Wx PRIx32   /* Print Elf32_Word in hexadecimal. */
#define PE32Ax PRIx32   /* Print Elf32_Addr in hexadecimal. */
#define PE32Ox PRIx32   /* Print Elf32_Off in hexadecimal. */
#define PE32Hx PRIx16   /* Print Elf32_Half in hexadecimal. */

/* Executable header.  See [ELF1] 1-4 to 1-8.
   This appears at the very beginning of an ELF binary. */
struct Elf32_Ehdr
  {
    unsigned char e_ident[16];
    Elf32_Half    e_type;
    Elf32_Half    e_machine;
    Elf32_Word    e_version;
    Elf32_Addr    e_entry;
    Elf32_Off     e_phoff;
    Elf32_Off     e_shoff;
    Elf32_Word    e_flags;
    Elf32_Half    e_ehsize;
    Elf32_Half    e_phentsize;
    Elf32_Half    e_phnum;
    Elf32_Half    e_shentsize;
    Elf32_Half    e_shnum;
    Elf32_Half    e_shstrndx;
  };

/* Program header.  See [ELF1] 2-2 to 2-4.
   There are e_phnum of these, starting at file offset e_phoff
   (see [ELF1] 1-6). */
struct Elf32_Phdr
  {
    Elf32_Word p_type;
    Elf32_Off  p_offset;
    Elf32_Addr p_vaddr;
    Elf32_Addr p_paddr;
    Elf32_Word p_filesz;
    Elf32_Word p_memsz;
    Elf32_Word p_flags;
    Elf32_Word p_align;
  };

/* Values for p_type.  See [ELF1] 2-3. */
#define PT_NULL    0            /* Ignore. */
#define PT_LOAD    1            /* Loadable segment. */
#define PT_DYNAMIC 2            /* Dynamic linking info. */
#define PT_INTERP  3            /* Name of dynamic loader. */
#define PT_NOTE    4            /* Auxiliary info. */
#define PT_SHLIB   5            /* Reserved. */
#define PT_PHDR    6            /* Program header table. */
#define PT_STACK   0x6474e551   /* Stack segment. */

/* Flags for p_flags.  See [ELF3] 2-3 and 2-4. */
#define PF_X 1          /* Executable. */
#define PF_W 2          /* Writable. */
#define PF_R 4          /* Readable. */

static bool setup_stack (void **esp);
static bool validate_segment (const struct Elf32_Phdr *, struct file *);
static bool load_segment (struct file *file, off_t ofs, uint8_t *upage,
                          uint32_t read_bytes, uint32_t zero_bytes,
                          bool writable);

/* Loads an ELF executable from FILE_NAME into the current thread.
   Stores the executable's entry point into *EIP
   and its initial stack pointer into *ESP.
   Returns true if successful, false otherwise. 
   Also sets up the stack by allocating a page for it. 
   */
bool
load (const char *file_name, void (**eip) (void), void **esp) 
{
  struct thread *t = thread_current ();
  struct Elf32_Ehdr ehdr;
  struct file *file = NULL;
  off_t file_ofs;
  bool success = false;
  int i;

  /* Allocate and activate page directory. */
  t->pagedir = pagedir_create ();
  if (t->pagedir == NULL) 
    goto done;
  process_activate ();

  /* Open executable file. */
  file = filesys_open (file_name);
  if (file == NULL) 
    {
      printf ("load: %s: open failed\n", file_name);
      goto done; 
    }

  t->executable = file;
  file_deny_write(file);

  /* Read and verify executable header. */
  if (file_read (file, &ehdr, sizeof ehdr) != sizeof ehdr
      || memcmp (ehdr.e_ident, "\177ELF\1\1\1", 7)
      || ehdr.e_type != 2
      || ehdr.e_machine != 3
      || ehdr.e_version != 1
      || ehdr.e_phentsize != sizeof (struct Elf32_Phdr)
      || ehdr.e_phnum > 1024) 
    {
      printf ("load: %s: error loading executable\n", file_name);
      goto done; 
    }

  /* Read program headers. */
  file_ofs = ehdr.e_phoff;
  for (i = 0; i < ehdr.e_phnum; i++) 
    {
      struct Elf32_Phdr phdr;

      if (file_ofs < 0 || file_ofs > file_length (file))
        goto done;
      file_seek (file, file_ofs);

      if (file_read (file, &phdr, sizeof phdr) != sizeof phdr)
        goto done;
      file_ofs += sizeof phdr;
      switch (phdr.p_type) 
        {
        case PT_NULL:
        case PT_NOTE:
        case PT_PHDR:
        case PT_STACK:
        default:
          /* Ignore this segment. */
          break;
        case PT_DYNAMIC:
        case PT_INTERP:
        case PT_SHLIB:
          goto done;
        case PT_LOAD:
          if (validate_segment (&phdr, file)) 
            {
              bool writable = (phdr.p_flags & PF_W) != 0;
              uint32_t file_page = phdr.p_offset & ~PGMASK;
              uint32_t mem_page = phdr.p_vaddr & ~PGMASK;
              uint32_t page_offset = phdr.p_vaddr & PGMASK;
              uint32_t read_bytes, zero_bytes;
              if (phdr.p_filesz > 0)
                {
                  /* Normal segment.
                     Read initial part from disk and zero the rest. */
                  read_bytes = page_offset + phdr.p_filesz;
                  zero_bytes = (ROUND_UP (page_offset + phdr.p_memsz, PGSIZE)
                                - read_bytes);
                }
              else 
                {
                  /* Entirely zero.
                     Don't read anything from disk. */
                  read_bytes = 0;
                  zero_bytes = ROUND_UP (page_offset + phdr.p_memsz, PGSIZE);
                }
              if (!load_segment (file, file_page, (void *) mem_page,
                                 read_bytes, zero_bytes, writable))
                goto done;
            }
          else
            goto done;
          break;
        }
    }

  /* Set up stack. */
  if (!setup_stack (esp))
    goto done;

  /* Start address. */
  *eip = (void (*) (void)) ehdr.e_entry;

  success = true;

 done:
  /* We arrive here whether the load is successful or not. */
  // file_close (file);
  return success;
}

/* load() helpers. */

static bool install_page (void *upage, void *kpage, bool writable);

/* Checks whether PHDR describes a valid, loadable segment in
   FILE and returns true if so, false otherwise. */
static bool
validate_segment (const struct Elf32_Phdr *phdr, struct file *file) 
{
  /* p_offset and p_vaddr must have the same page offset. */
  if ((phdr->p_offset & PGMASK) != (phdr->p_vaddr & PGMASK)) 
    return false; 

  /* p_offset must point within FILE. */
  if (phdr->p_offset > (Elf32_Off) file_length (file)) 
    return false;

  /* p_memsz must be at least as big as p_filesz. */
  if (phdr->p_memsz < phdr->p_filesz) 
    return false; 

  /* The segment must not be empty. */
  if (phdr->p_memsz == 0)
    return false;
  
  /* The virtual memory region must both start and end within the
     user address space range. */
  if (!is_user_vaddr ((void *) phdr->p_vaddr))
    return false;
  if (!is_user_vaddr ((void *) (phdr->p_vaddr + phdr->p_memsz)))
    return false;

  /* The region cannot "wrap around" across the kernel virtual
     address space. */
  if (phdr->p_vaddr + phdr->p_memsz < phdr->p_vaddr)
    return false;

  /* Disallow mapping page 0.
     Not only is it a bad idea to map page 0, but if we allowed
     it then user code that passed a null pointer to system calls
     could quite likely panic the kernel by way of null pointer
     assertions in memcpy(), etc. */
  if (phdr->p_vaddr < PGSIZE)
    return false;

  /* It's okay. */
  return true;
}

/* Loads a segment starting at offset OFS in FILE at address
   UPAGE.  In total, READ_BYTES + ZERO_BYTES bytes of virtual
   memory are initialized, as follows:

        - READ_BYTES bytes at UPAGE must be read from FILE
          starting at offset OFS.

        - ZERO_BYTES bytes at UPAGE + READ_BYTES must be zeroed.

   The pages initialized by this function must be writable by the
   user process if WRITABLE is true, read-only otherwise.

   Return true if successful, false if a memory allocation error
   or disk read error occurs.

   REMOVED CODE FROM LOAD_SEGMENT:
*/

//      struct thread *t = thread_current ();
//      uint8_t *kpage = pagedir_get_page (t->pagedir, upage);
//
//      if (kpage == NULL){
//
//        /* Get a new page of memory. */
//        kpage = palloc_get_page (PAL_USER);
//        if (kpage == NULL){
//          return false;
//        }
//
//        /* Add the page to the process's address space. */
//        if (!install_page (upage, kpage, writable))
//        {
//            frame_free(kpage);
//          return false;
//        }
//
//      } else {
//
//        /* Check if writable flag for the page should be updated */
//        if(writable && !pagedir_is_writable(t->pagedir, upage)){
//          pagedir_set_writable(t->pagedir, upage, writable);
//        }
//
//      }
//
//      /* Load data into the page. */
//      if (file_read (file, kpage, page_read_bytes) != (int) page_read_bytes){
//        return false;
//      }
//      memset (kpage + page_read_bytes, 0, page_zero_bytes);


static bool
load_segment (struct file *file, off_t ofs, uint8_t *upage,
              uint32_t read_bytes, uint32_t zero_bytes, bool writable) 
{
  ASSERT ((read_bytes + zero_bytes) % PGSIZE == 0);
  ASSERT (pg_ofs (upage) == 0);
  ASSERT (ofs % PGSIZE == 0);

  file_seek (file, ofs);
  while (read_bytes > 0 || zero_bytes > 0) 
    {
      /* Calculate how to fill this page.
         We will read PAGE_READ_BYTES bytes from FILE
         and zero the final PAGE_ZERO_BYTES bytes. */
      size_t page_read_bytes = read_bytes < PGSIZE ? read_bytes : PGSIZE;
      size_t page_zero_bytes = PGSIZE - page_read_bytes;

      struct spte *spte = malloc(sizeof(struct spte));

      if (!spte) {
          return false;
      }

      spte->upage = upage;
      spte->type = PAGE_FILE;
      spte->writable = writable;
      spte->offset = ofs;
      spte->read_bytes = read_bytes < PGSIZE ? read_bytes : PGSIZE;
      spte->is_in_memory = false;
      spte -> is_in_swap = false;

      if (!spt_insert(thread_current(), spte)) {
          free(spte);
          return false;
      }

      /* Advance. */
      read_bytes -= page_read_bytes;
      zero_bytes -= page_zero_bytes;
      upage += PGSIZE;
    }
  return true;
}

/* Create a minimal stack by mapping a zeroed page at the top of
   user virtual memory. */
static bool
setup_stack (void **esp) 
{
  uint8_t *kpage;
  bool success = false;

  //question: just to confirm, we have no way of accessing upage right?
  //questoin: do we disable interrupts ? and is passing in the thread, instead of calling thread in frame allocate good design?
  void *upage = (void *)((uint8_t *)PHYS_BASE - PGSIZE);

  struct spte *spte = malloc(sizeof(struct spte));
  if (!spte) {
      return false;
  }

  spte->upage = upage;
  spte->type = PAGE_ZERO;
  spte->writable = true;
  spte->is_in_memory = false;
  spte->is_in_memory = false;

  if (!spt_insert(thread_current(), spte)) {
      free(spte);
      return false;
  }

  *esp = PHYS_BASE;
  return true;
}

/* Adds a mapping from user virtual address UPAGE to kernel
   virtual address KPAGE to the page table.
   If WRITABLE is true, the user process may modify the page;
   otherwise, it is read-only.
   UPAGE must not already be mapped.
   KPAGE should probably be a page obtained from the user pool
   with palloc_get_page().
   Returns true on success, false if UPAGE is already mapped or
   if memory allocation fails. */
static bool
install_page (void *upage, void *kpage, bool writable)
{
  struct thread *t = thread_current ();

  /* Verify that there's not already a page at that virtual
     address, then map our page there. */
  return (pagedir_get_page (t->pagedir, upage) == NULL
          && pagedir_set_page (t->pagedir, upage, kpage, writable));
}

static void push(void **esp, unsigned size, void *value){
  *esp -= size;
  memcpy(*esp, value, size);
}

static void push_zeros(void **esp, unsigned size) {
  *esp -= size;
  // Set the memory to zeros
  memset(*esp, 0, size);
}

//question: have i cleaned up all reasources properly?
void process_vm_cleanup(struct thread *t) {

    //question: because we assumed memory mapped region are all writeable, we dont have to consult filemap right???
    struct hash_iterator mmap_it;
    hash_first(&mmap_it, &t->mmap_table);


    while (hash_next(&mmap_it)) {
        struct mmap_entry *entry = hash_entry(hash_cur(&mmap_it), struct mmap_entry, hash_elem);
        munmap(entry->mapping_id);
    }

    mmap_table_destroy(&t->mmap_table);


    struct hash_iterator it;
    hash_first(&it, &t->spt);

    while (hash_next(&it)) {

        struct spte *entry = hash_entry(hash_cur(&it), struct spte, hash_elem);

        if (entry->is_in_memory) {

            struct frame_entry *frame = frame_lookup(entry->upage);

            if (frame == NULL) {
                PANIC("fram in memory but not found in frame table : ((((");
            }

            if (entry->type == PAGE_FILE && !entry->writable) {

                struct fme *fme = fm_table_lookup(entry->file, entry->offset);

                if (fme != NULL) {
                    fm_table_decrement_ref(fme);

                    if (fme->ref_count == 0) {
                        fm_table_remove(entry->file, entry->offset);
                        frame_free(frame->frame_addr);
                    }

                }


            } else if (entry->type == PAGE_SWAP) {
                swap_drop(entry->swap_slot);
                frame_free(frame->frame_addr);
            } else {
                frame_free(frame->frame_addr);
            }

            hash_delete(&frame_table, &frame->hash_elem); //TODO which table dafuq
            free(frame);
        } else if (entry->type == PAGE_SWAP) {
            swap_free(entry->swap_slot); //TODO: undestand differences between swap free and swap drop
            swap_drop(entry->swap_slot);
        }

        hash_delete(&t->spt, &entry->hash_elem);
        free(entry);

    }


    spt_destroy(t);
    pagedir_destroy(t->pagedir);
    mmap_table_destroy(&t->mmap_table);


}

struct file *process_get_file(int fd, struct thread *t) {

    return (fd < 2 || fd >= t->next_fd) ? NULL : fd_table_find(t, fd);

}

bool validate_mmap_input(int fd, void *addr) {

    //check page allignmenet
    if (addr == NULL  || pg_ofs(addr) != 0) {
        return false;
    }

    struct thread *cur = thread_current();

    if (addr >= PHYS_BASE || spt_lookup(cur, addr) != NULL) {
        return false;
    }

    struct file *file = process_get_file(fd, thread_current()); //TODO idek if this is the right thread
    if (file == NULL || file_length(file) == 0) {
        return false;
    }

    return true;



}