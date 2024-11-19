#include "userprog/exception.h"
#include <inttypes.h>
#include <stdio.h>
#include "userprog/gdt.h"
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "userprog/child_parent_map.h"
#include "lib/user/syscall.h"
#include "vm/supp_page_table.h"
#include "devices/swap.h"
#include "vm/frametable.h"
#include "userprog/pagedir.h"

#define MAX_STACK_SIZE (8 * 1024 * 1024)

/* Number of page faults processed. */
static long long page_fault_cnt;

static void kill (struct intr_frame *);
static void page_fault (struct intr_frame *);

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
      exit(-1);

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
   [IA32-v3a] section 5.15 "Exception and Interrupt Reference".

The page fault basically uses the supp page table to help load a page into memory

   */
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

  if (!not_present) {
      exit(-1);
  }

  write = (f->error_code & PF_W) != 0;
  user = (f->error_code & PF_U) != 0;

  //handling the user / kernel mode edge case (we can only directly read esp from frame if in user, not in kernel)
  void *esp = user ? f->esp : thread_current()->saved_esp;

  if (fault_addr >= PHYS_BASE - MAX_STACK_SIZE && fault_addr < PHYS_BASE  && fault_addr + 32 >= esp) {

        void *frame = frame_allocate(fault_addr);

        if (frame == NULL) {
            exit(-1);
        }

        if (!install_page(pg_round_down(fault_addr)), frame, true) {
            free_frame_by_addr(frame);
            exit(-1)
        }
        return;

    }

  //quesiton: do i disable interrupts?
  struct page_entry *entry = find_page_entry(&(thread_current()->supp_page_table), fault_addr);

  if (entry == NULL) {
      exit(-1);
  }

  void *frame = frame_allocate(fault_addr);

  if (frame == NULL) {
      exit(-1);
  }

  //heavily inspired by load segment
  switch(entry->source) {

      case SWAP:

          swap_in(entry->data.swap_slot_id, frame);
          break;

      case ZERO:

          memset(frame, 0, PGSIZE);
          break;

      case FILE:


          file_seek(entry->data.file_data, entry->data.file_data.offset);

          int bytes_read = file_read(entry->data.file_data.file, frame, entry->data.file_data.read_bytes);

          if (bytes_read != (int) entry->data.file_data.read_bytes) {
              free_frame_by_addr(frame);
              exit(-1);
          }

          memset(frame + entry->data.file_data.read_bytes, 0, entry->data.file_data.zero_bytes)
          break;

      default:
          free_frame_by_addr(frame);
          exit(-1);
  }

  //maps virtual user page (stored in fault_addr) to the kernel page (frame)
  bool page_added_to_dir = install_page(fault_addr, frame, entry->writable);

  //if it doesnt work free all the things we have allocated
  if (!page_added_to_dir) {
      free_frame_by_addr(frame);
      exit(-1);
  }

  //question: do i disable interrupts
  remove_page_entry(&(thread_current()->supp_page_table), fault_addr);


}

