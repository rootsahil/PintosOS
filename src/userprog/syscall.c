#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"

static void syscall_handler (struct intr_frame *);

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  int syscall_number = *((int*)f->esp);
  
  switch(syscall_number){
    case SYS_EXIT:{
      int status = *((int*)f->esp + 1);
      sys_exit(status);
      break;
    }
    case SYS_WRITE:{
      int fd = *((int*)f->esp + 2);
      const void *buffer = *((void**)f->esp + 2);
      unsigned size = *((unsigned*)f->esp + 3);
      f->eax = sys_write(fd, buffer, size);
      break;
    }
    default: 
      printf("Unimplemented system call!\n");
      thread_exit();
    
  }
}

static int sys_write(int fd, const void *buffer, unsigned size){
  if (fd==1){
    putbuf(buffer, size);
    return size;
  }
  return -1;

}