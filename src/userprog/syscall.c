#include "userprog/syscall.h"
#include "userprog/pagedir.h"
#include "threads/vaddr.h"
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "lib/user/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#define SYSTEM_CONSOLE 1
#define MAX_CONSOLE_WRITE_SIZE 512 

static void syscall_handler (struct intr_frame *);

static void sys_halt(void);

static void sys_exit(int status);

static pid_t sys_exec(const char *file);

static int sys_wait(pid_t pid);

static bool sys_create(const char *file, unsigned initial_size);

static bool sys_remove(const char *file);

static int sys_open(const char *file);

static int sys_filesize(int fd);

static int sys_read(int fd, void *buffer, unsigned size);

static int sys_write(int fd, const void *buffer, unsigned size);

static void sys_seek(int fd, unsigned position);

static unsigned sys_tell(int fd);

static void sys_close(int fd);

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
  thread_exit(); 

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

/*checks if memory can be accessed, if not, 
terminates current process and frees its resources*/
bool safe_access(void *pointer){
  if (pointer != NULL) { //not a null pointer
    if (is_user_vaddr(pointer)){ //is a user virtual address (not kernel)
      if (pagedir_get_page(thread_current()->pagedir, pointer) != NULL){ //points to mapped virtual memory
        return true;
      }
    }
  }
  thread_exit(); 
  //thread_exit will release all locks, and then calls 
  //process_exit, which frees the page
  return false;
}