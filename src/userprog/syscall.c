#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#define SYSTEM_CONSOLE 1
#define MAX_CONSOLE_WRITE_SIZE 512 

static void syscall_handler (struct intr_frame *);
static int sys_write(int fd, const void *buffer, unsigned size);
static void sys_exit(int status);
void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  printf("System call\n");
  int syscall_number = *((int*)f->esp);
  
  switch(syscall_number){
    case SYS_EXIT:{
      int status = *((int*)f->esp + 1);
      sys_exit(status);
      break;
    }
    case SYS_WRITE:{
      int fd = *((int*)f->esp + 1);
      const void *buffer = *((const void**)f->esp + 2);
      unsigned size = *((unsigned*)f->esp + 3);
      f->eax = sys_write(fd, buffer, size);
      break;
    }
    default: 
      printf("Unimplemented system call!\n");
      thread_exit();
    
  }
}

static void sys_exit(int status) {

  thread_current()->exit_status = status;
  process_exit(); 

}

static int sys_write(int fd, const void *buffer, unsigned size){
  if (fd == SYSTEM_CONSOLE) {

    if (size <= MAX_CONSOLE_WRITE_SIZE) {
      // For small buffers, write all at once to avoid interleaving
      putbuf(buffer, size);
      return size;

    } else {
      // for large buffers, break it into chunks
      unsigned offset = 0;
      
      while (offset < size) {
        unsigned chunkSize = (size - offset) > MAX_CONSOLE_WRITE_SIZE ? MAX_CONSOLE_WRITE_SIZE : (size - offset);
        putbuf(buffer + offset, chunkSize);
        offset += chunkSize;
      }

      return offset; 

    }
    
  }

  return -1;

}