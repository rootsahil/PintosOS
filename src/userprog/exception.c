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

#define MAX_STACK_SIZE (8 * (1 << 20)) // 8MB   
#define PAGE_SIZE (4 * (1 << 10)) // 4kB

typedef void (*page_load_func)(struct spte *entry, void *frame);

/* Number of page faults processed. */
static int page_fault_cnt;

static void kill (struct intr_frame *);
static void page_fault (struct intr_frame *);
static bool install_page (void *upage, void *kpage, bool writable);



page_load_func page_load_file(struct spte *entry, void *frame) {
 
    //writeable file logic
    if (entry->writable) {
        file_seek(entry->file, entry->offset);
        int bytes_read = file_read(entry->file, frame, entry->read_bytes);

        if (bytes_read != (int) entry->read_bytes) {
            frame_free(frame);
            printf("%s: There was an error when we tried to load in a file (check page fault in eception.c)\n",
                   thread_current()->name);
            thread_exit();
        }

        memset(frame + entry->read_bytes, 0, entry->zero_bytes);
        frame_insert(frame, entry->upage, thread_current());

        return;
    }

    //read only file logic

    struct fme *existing_fme = fm_table_lookup(entry->file, entry->offset);

    if (existing_fme != NULL) {
        frame_free(frame);
        frame = existing_fme->frame_addr;
        
        fm_table_increment_ref(existing_fme);

    } else {

        file_seek(entry->file, entry->offset);
        int bytes_read = file_read(entry->file, frame, entry->read_bytes);

        if (bytes_read != (int) entry->read_bytes) {
            frame_free(frame);
            printf("%s: Error reading file in page_load_file (exception.c)\n", thread_current()->name);
            thread_exit();
        }

        memset(frame + entry->read_bytes, 0, entry->zero_bytes);
        fm_table_insert(entry->file, entry->offset, entry->read_bytes, entry->zero_bytes, frame);
    }

    //update supplemental page table - should i update supp page tbale here since ill have to do it for if fme exists and fme doesnt eist
    entry->is_in_memory = true;
    entry->is_in_swap = false;
}

page_load_func page_load_swap(struct spte *entry, void *frame) {
    swap_in(entry->swap_slot, frame);
}

page_load_func page_load_zero(struct spte *entry, void *frame) {
    memset(frame, 0, PGSIZE);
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

/* 
  We get a page fault for a page corresponding to some file segment. 
  This is a single page fault.
  We then load the part of the file segment into the page.
*/
page_load_func page_load_segment(struct spte *entry, void *frame) {
    // Read bytes starting from offset OFS in the file
  file_seek (entry->file, entry->offset);
 
    
    /* Check if virtual page already allocated */
    struct thread *t = thread_current ();
    uint8_t *kpage = pagedir_get_page (t->pagedir, entry->upage);

    /* Load data into the page. */
    if (file_read (entry->file, kpage, entry->read_bytes) != (int) entry->read_bytes){
      // Disk read error -> load error

      return false; 
    }
    memset (kpage + entry->read_bytes, 0, entry->zero_bytes);

    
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
  page_load_handlers[PAGE_ZERO] = page_load_zero;
  page_load_handlers[PAGE_SEGMENT] = page_load_segment;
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
      // printf ("%s: dying due to interrupt %#04x (%s).\n",
      //         thread_name (), f->vec_no, intr_name (f->vec_no));
      // intr_dump_frame (f);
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

  //(f->error_code & PF_W && !spte->writable)

  //checking if the fault is valid
  // TODO: The check for !not_present is failing

  if (!is_user_vaddr(fault_addr)) {
    sys_exit(-1);
  }

  // Locate page that faulted in SPT.
  // printf("faultaddr: %x, thread: %s\n", pg_round_down(fault_addr), cur->name);

  struct spte *spte = spt_lookup(cur, pg_round_down(fault_addr));

  if (spte != NULL){ // allocate new frame and load
  // printf("spt nonsense");

  // If the supplemental page table indicates that the user process should not expect any data
  // at the address it was trying to access, or if the page lies within kernel virtual memory, or if
  // the access is an attempt to write to a read-only page, then the access is invalid. Any invalid
  // access terminates the process and thereby frees all of its resources.

    page_load_func loading_function = page_load_handlers[spte->type];

    //loading spte into memory and deleting its entry in the spt
    ASSERT (loading_function != NULL);
    void* frame = frame_allocate(fault_addr, cur);
    
    void *kpage = pagedir_get_page(cur->pagedir, spte->upage);
    if (kpage == NULL){
      
      /* Get a new page of memory. */
      kpage = frame_allocate (spte->upage, cur);
      if (kpage == NULL){
        // fail
        return false;
      }
      
      /* Add the page to the process's address space. */
      
      if (!install_page (spte->upage, kpage, spte->writable)) 
      {
        frame_free (kpage);
        return false; 
      }     
      } else {
      /* Check if writable flag for the page should be updated */
      if(spte->writable && !pagedir_is_writable(cur->pagedir, spte->upage)){
        pagedir_set_writable(cur->pagedir, spte->upage, spte->writable); 
      }
    }
    loading_function(spte, frame);
    spte->is_in_memory = true;
      
    } else if (fault_addr < PHYS_BASE || fault_addr >= esp || fault_addr == esp - 4 || fault_addr == esp - 32){
    // stack growth implemented 
    
    // if growing the stack will exceed the max stack size, exi
    if ((PHYS_BASE - pg_round_down(fault_addr)) > MAX_STACK_SIZE) {
      sys_exit(-1);
    }

     /* Insert the new stack page into the supplemental page table. */
    if (!spt_insert(cur, pg_round_down(fault_addr), PAGE_ZERO, true, NULL, 0, 0, PGSIZE, 0)) {
      sys_exit(-1);
    }

        /* Update the spte flags. */
    struct spte *new_spte = spt_lookup(cur, pg_round_down(fault_addr));
    if (new_spte != NULL) {
      new_spte->is_in_memory = true;
      new_spte->is_in_swap = false;
    }

    void *frame = frame_allocate(pg_round_down(fault_addr), cur);

    if (frame == NULL) {
      sys_exit(-1);
    }

    void *kpage = palloc_get_page(PAL_USER | PAL_ZERO);

    if (kpage == NULL) {
      sys_exit(-1);
    }

    memset(kpage, 0, PGSIZE);

    if (!install_page(pg_round_down(fault_addr), kpage, true)) {
      palloc_free_page(kpage);
      frame_free(frame); 
      sys_exit(-1);
    }
    

  } 
   else  {
    printf ("Page fault at %p: %s error %s page in %s context.\n",
          fault_addr,
          not_present ? "not present" : "rights violation",
          write ? "writing" : "reading",
          user ? "user" : "kernel");
    kill (f);

  }

  
}


// void page_fault(struct intr_frame *f) {
//   bool not_present;  /* True: not-present page, false: writing r/o page. */
//   bool write;        /* True: access was write, false: access was read. */
//   bool user;         /* True: access by user, false: access by kernel. */
//   void *fault_addr;  /* Fault address. */

//   /* Obtain faulting address, the virtual address that was accessed to cause the fault. */
//   asm ("movl %%cr2, %0" : "=r" (fault_addr));

//   /* Turn interrupts back on (they were only off so that we could be assured of reading CR2 before it changed). */
//   intr_enable();

//   /* Count page faults. */
//   page_fault_cnt++;

//   /* Determine cause. */
//   not_present = (f->error_code & PF_P) == 0;
//   write = (f->error_code & PF_W) != 0;
//   user = (f->error_code & PF_U) != 0;

//   struct thread *cur = thread_current();
//   void *esp = user ? f->esp : cur->saved_user_esp;

//   /* Check if the fault address is a valid user address. */
//   if (!is_user_vaddr(fault_addr)) {
//     sys_exit(-1);
//   }

//   /* Locate the page that faulted in the supplemental page table. */
//   struct spte *spte = spt_lookup(cur, pg_round_down(fault_addr));
//   if (spte != NULL) {
    
//     /* Obtain a frame to store the page. */
//     void *frame = frame_allocate(fault_addr, cur);
//     if (frame == NULL) {
//       frame = frame_evict(); // Eviction if necessary
//     }

//     /* Fetch the data into the frame. */
//     page_load_func loading_function = page_load_handlers[spte->type];
//     ASSERT(loading_function != NULL);
//     loading_function(spte, frame);

//     /* Point the page table entry for the faulting virtual address to the frame. */
//     if (!install_page(spte->upage, frame, spte->writable)) {
//       frame_free(frame);
//       sys_exit(-1);
//     }

//     spte->is_in_memory = true;
//   }
  
  // else if (fault_addr < PHYS_BASE || fault_addr >= esp || fault_addr == esp - 4 || fault_addr == esp - 32){
  //   // stack growth implemented 
  //   printf("poopppp");
    
  //   // if growing the stack will exceed the max stack size, exi
  //   if ((PHYS_BASE - pg_round_down(fault_addr)) > MAX_STACK_SIZE) {
  //     sys_exit(-1);
  //   }

  //   void *frame = frame_allocate(pg_round_down(fault_addr), cur);

  //   if (frame == NULL) {
  //     sys_exit(-1);
  //   }

  //   memset(frame, 0, PGSIZE);

  //   if (!install_page(pg_round_down(fault_addr), frame, true)) {
  //     frame_free(frame);
  //     sys_exit(-1);
  //   }
    
  // } else {
//     /* Invalid access, terminate the process. */
//     printf("Page fault at %p: %s error %s page in %s context.\n",
//            fault_addr,
//            not_present ? "not present" : "rights violation",
//            write ? "writing" : "reading",
//            user ? "user" : "kernel");
//     sys_exit(-1);
//   }
// }