#include "userprog/exception.h"
#include <inttypes.h>
#include <stdio.h>
#include "userprog/gdt.h"
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "userprog/child_parent_map.h"
#include "vm/spt.h"
#include "vm/frametable.h"
#include "filesys/file.h"
#include "vm/filemap.h"
#include "userprog/syscall.h"
#include "pagedir.h"
#include "process.h"
#include "vm/filemap.h"


#define MAX_STACK_SIZE (8 * (1 << 20)) // 8MB   
#define PAGE_SIZE (4 * (1 << 10)) // 4kB


typedef void (*page_load_func)(struct spte *entry, void *frame);

/* Number of page faults processed. */
static int page_fault_cnt;

static void kill (struct intr_frame *);
static void page_fault (struct intr_frame *);


page_load_func page_load_swap(struct spte *entry, void *frame) {
   /* I/O Operation */
    swap_in(frame, SPTE_SWAP(entry));
    // Must have been dirty. Set dirty bit
    pagedir_set_dirty(thread_current()->pagedir, entry->upage, true);

    // printf("Swapping in %x, slot:%i, upage: %x\n", frame, SPTE_SWAP(entry), entry->upage);

}

page_load_func page_load_zero(struct spte *entry, void *frame) {
    memset(frame, 0, PGSIZE);
}

/* 
  We get a page fault for a page corresponding to some file segment. 
  This is a single page fault.
  We then load the part of the file segment into the page.
*/
page_load_func page_load_file(struct spte *entry, void *frame) {
    // Read bytes starting from offset OFS in the file
  lock_acquire(&file_lock);
  file_seek (SPTE_FILE(entry, file), SPTE_FILE(entry, offset));
 
    
    /* Check if virtual page already allocated */
    struct thread *t = thread_current ();

    /* I/O Operation*/
    size_t bytes_read = file_read (SPTE_FILE(entry, file), frame, SPTE_FILE(entry, read_bytes));
    /* Load data into the page. */
    if (bytes_read != (int) SPTE_FILE(entry, read_bytes)) {
      // Disk read error -> load error

      return false; 
    }
    memset (frame + SPTE_FILE(entry, read_bytes), 0, SPTE_FILE(entry, zero_bytes));

  // If read only segment of the file, keep track in the fm-table for sharing
  if (!entry->writable){
      fm_table_insert(file_reopen(SPTE_FILE(entry, file)), SPTE_FILE(entry, offset), frame);
      // printf("create, owner: %x, upage: %x, kpage: %x\n", thread_current(), entry->upage, frame);

  }
  lock_release(&file_lock);



}

page_load_func page_load_handlers[PAGE_TYPES_SIZE];

/* Registers handlers for interrupts that can be caused by user
   programs.

   In a real Unix-like OS, most of these interrupts would be
   passed along to the user process in the form of signals, as
   described in [SV-386] 3-24 and 3-25, but we don't implement
   signals.  Instead, we'll make them simply kill the user
   process.

   Page faults are an exception.  Here they are treated the same
   way as other exceptions, but this will need to change to
   implement virtual memory.

   Refer to [IA32-v3a] section 5.15 "Exception and Interrupt
   Reference" for a description of each of these exceptions. */
   
void
exception_init (void) 
{
  /* These exceptions can be raised explicitly by a user program,
     e.g. via the INT, INT3, INTO, and BOUND instructions.  Thus,
     we set DPL==3, meaning that user programs are allowed to
     invoke them via these instructions. */
  intr_register_int (3, 3, INTR_ON, kill, "#BP Breakpoint Exception");
  intr_register_int (4, 3, INTR_ON, kill, "#OF Overflow Exception");
  intr_register_int (5, 3, INTR_ON, kill, "#BR BOUND Range Exceeded Exception");

  /* These exceptions have DPL==0, preventing user processes from
     invoking them via the INT instruction.  They can still be
     caused indirectly, e.g. #DE can be caused by dividing by
     0.  */
  intr_register_int (0, 0, INTR_ON, kill, "#DE Divide Error");
  intr_register_int (1, 0, INTR_ON, kill, "#DB Debug Exception");
  intr_register_int (6, 0, INTR_ON, kill, "#UD Invalid Opcode Exception");
  intr_register_int (7, 0, INTR_ON, kill, "#NM Device Not Available Exception");
  intr_register_int (11, 0, INTR_ON, kill, "#NP Segment Not Present");
  intr_register_int (12, 0, INTR_ON, kill, "#SS Stack Fault Exception");
  intr_register_int (13, 0, INTR_ON, kill, "#GP General Protection Exception");
  intr_register_int (16, 0, INTR_ON, kill, "#MF x87 FPU Floating-Point Error");
  intr_register_int (19, 0, INTR_ON, kill, "#XF SIMD Floating-Point Exception");

  /* Most exceptions can be handled with interrupts turned on.
     We need to disable interrupts for page faults because the
     fault address is stored in CR2 and needs to be preserved. */
  intr_register_int (14, 0, INTR_OFF, page_fault, "#PF Page-Fault Exception");

  // Initialize page load handlers
  page_load_handlers[PAGE_FILE] = page_load_file;
  page_load_handlers[PAGE_SWAP] = page_load_swap;
}

/* Prints exception statistics. */
void
exception_print_stats (void) 
{
  printf ("Exception: %lld page faults\n", page_fault_cnt);
}

/* Handler for an exception (probably) caused by a user process. */
static void
kill (struct intr_frame *f) 
{
  /* This interrupt is one (probably) caused by a user process.
     For example, the process might have tried to access unmapped
     virtual memory (a page fault).  For now, we simply kill the
     user process.  Later, we'll want to handle page faults in
     the kernel.  Real Unix-like operating systems pass most
     exceptions back to the process via signals, but we don't
     implement them. */
     
  /* The interrupt frame's code segment value tells us where the
     exception originated. */
   enum intr_level old_level = intr_disable();
   struct thread *cur = thread_current();
   child_parent_map_find(cur->tid)->child_is_terminated_by_kernel = true;

      
  switch (f->cs)
    {
    case SEL_UCSEG:
      /* User's code segment, so it's a user exception, as we
         expected.  Kill the user process. 
         Exits the process with -1 
      */
      printf ("%s: dying due to interrupt %#04x (%s).\n",
              thread_name (), f->vec_no, intr_name (f->vec_no));
      intr_dump_frame (f);
      sys_exit(-1);

    case SEL_KCSEG:
      /* Kernel's code segment, which indicates a kernel bug.
         Kernel code shouldn't throw exceptions.  (Page faults
         may cause kernel exceptions--but they shouldn't arrive
         here.)  Panic the kernel to make the point.  */
      intr_dump_frame (f);
      PANIC ("Kernel bug - unexpected interrupt in kernel"); 

    default:
      /* Some other code segment?  
         Shouldn't happen.  Panic the kernel. */
      printf ("Interrupt %#04x (%s) in unknown segment %04x\n",
             f->vec_no, intr_name (f->vec_no), f->cs);
      PANIC ("Kernel bug - this shouldn't be possible!");
    }
}

/* Page fault handler.  This is a skeleton that must be filled in
   to implement virtual memory.  Some solutions to task 2 may
   also require modifying this code.

   At entry, the address that faulted is in CR2 (Control Register
   2) and information about the fault, formatted as described in
   the PF_* macros in exception.h, is in F's error_code member.  The
   example code here shows how to parse that information.  You
   can find more information about both of these in the
   description of "Interrupt 14--Page Fault Exception (#PF)" in
   [IA32-v3a] section 5.15 "Exception and Interrupt Reference". */
static void
page_fault (struct intr_frame *f) 
{

// printf("fault");

  bool not_present;  /* True: not-present page, false: writing r/o page. */
  bool write;        /* True: access was write, false: access was read. */
  bool user;         /* True: access by user, false: access by kernel. */
  void *fault_addr;  /* Fault address. */

  /* Obtain faulting address, the virtual address that was
     accessed to cause the fault.  It may point to code or to
     data.  It is not necessarily the address of the instruction
     that caused the fault (that's f->eip).
     See [IA32-v2a] "MOV--Move to/from Control Registers" and
     [IA32-v3a] 5.15 "Interrupt 14--Page Fault Exception
     (#PF)". */
  asm ("movl %%cr2, %0" : "=r" (fault_addr));

  /* Turn interrupts back on (they were only off so that we could
     be assured of reading CR2 before it changed). */
  intr_enable ();

  /* Count page faults. */
  page_fault_cnt++;


  /* Determine cause. */
  not_present = (f->error_code & PF_P) == 0;
  write = (f->error_code & PF_W) != 0;
  user = (f->error_code & PF_U) != 0;
  
  struct thread *cur = thread_current();
  void *esp = user ? f->esp : cur->saved_user_esp; 


  //checking if the fault is valid

  if (!is_user_vaddr(fault_addr) || fault_addr == NULL) {
    sys_exit(-1);
  }

  // Locate page that faulted in SPT.
  struct spte *spte = spt_lookup(cur, pg_round_down(fault_addr));
  

  // If the supplemental page table indicates that the user process should not expect any data
  // at the address it was trying to access, or if the page lies within kernel virtual memory, or if
  // the access is an attempt to write to a read-only page, then the access is invalid. Any invalid
  // access terminates the process and thereby frees all of its resources.

  /* I/O operation needed to write to data into the faulted page */
  if (spte){

    page_load_func loading_function = page_load_handlers[spte->type];

    ASSERT (loading_function != NULL);

    if (!spte->writable && write){
      sys_exit(-1);
    }
    void *kpage = pagedir_get_page(cur->pagedir, spte->upage);

    /* Check if the page upage has already been installed*/
    if (kpage == NULL){
      struct fme *fme = NULL;
      if (spte->type == PAGE_FILE){
        fme = fm_table_lookup(SPTE_FILE(spte, file), SPTE_FILE(spte, offset));
      }

      if (fme){
        // Don't need to load.  Just map the frame.
        kpage = fme->frame_addr;
        struct owner_entry *owner_entry = malloc(sizeof(struct owner_entry));
        printf("found fme, owner: %x, upage: %x\n", cur, spte->upage);
        owner_entry->owner = cur;
        owner_entry->upage = spte->upage;
        struct frame_entry *frame_entry = frame_lookup(kpage);
        ASSERT(frame_entry);
        list_push_back(&frame_entry->owner_list, &owner_entry->list_elem);
        ASSERT (pagedir_set_page(cur->pagedir, spte->upage, kpage, spte->writable));

      } 
      else {
      /* Get a new page of memory. */
        kpage = frame_allocate (spte->upage, cur);
        // printf("Allocating new frame for faultaddr: %x, kpage: %x, writable: %i\n", spte->upage,kpage, spte->writable);
        ASSERT(kpage);
        ASSERT (pagedir_set_page(cur->pagedir, spte->upage, kpage, spte->writable));
        loading_function(spte, kpage);

      }
    } 
    spte->state = IS_IN_MEMORY;
  } 

  else if (fault_addr < PHYS_BASE && (fault_addr >= esp || fault_addr == esp - 32 || fault_addr == esp - 4)){
    // stack growth implemented 
    
    // if growing the stack will exceed the max stack size, exi
    if ((PHYS_BASE - pg_round_down(fault_addr)) > MAX_STACK_SIZE) {
      sys_exit(-1);
    }

    void *frame = frame_allocate(pg_round_down(fault_addr), cur);
    spte = spt_create_swap_entry(pg_round_down(fault_addr), -1);
    spte->state = IS_IN_MEMORY;
    spt_insert(cur, spte);
    if (frame == NULL) {
      sys_exit(-1);
    }


    memset(frame, 0, PGSIZE);

    if (!install_page(pg_round_down(fault_addr), frame, true)) {
      sys_exit(-1);
    }
    ASSERT(pagedir_get_page(cur->pagedir, pg_round_down(fault_addr)) != NULL);
  } 

  else {
    sys_exit(-1);
  }
  
}
