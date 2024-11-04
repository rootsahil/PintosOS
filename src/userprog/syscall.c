#include "userprog/syscall.h"
#include "user/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "devices/shutdown.h"
#include "userprog/pagedir.h"
#include "threads/vaddr.h"
#include "threads/thread.h"
#include "lib/user/syscall.h"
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

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static bool get_arguments(struct intr_frame *f, void **args, int n) {
  
  for (int i = 0; i < n; i++) {
    *((const void**)f->esp + 2);
    void *arg_ptr = (void *) ((uint8_t *) f->esp + (i+1));

    //CHECK IF ARG_PTR IS VALID - IMPLEMENT LATER TODO

    args[i] = *(void **)arg_ptr;
    
  }
  
  return true; 

}


static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  printf("System call\n");
  int syscall_number = *((int*)f->esp);
  
  switch(syscall_number){

    case SYS_HALT: {
      sys_halt();
      break; 
    }

    case SYS_EXIT:{

      void *args[1];

      if (get_arguments(f, args, 1)) {
        int status = (int)(uintptr_t) args[0];
        sys_exit(status);
      }

      break;
    }
    case SYS_WRITE:{

      void *args[3];

      if (get_arguments(f, args, 3)) {
          int fd = (int)(uintptr_t) args[0];
          const void *buffer = (const void *) args[1];
          unsigned size = (unsigned)(uintptr_t) args[2]; 
          f->eax = sys_write(fd, buffer, size);
      }
      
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

/* 
  Turns off pintos ?  lol
*/
static void sys_halt (void){
  shutdown_power_off();
}

static int sys_wait (pid_t child_pid){
  return process_wait(child_pid); // TODO 
}

/* Executes a process and waits for it's ELF to be loaded. 
   Returns -1 if unsuccesful, otherwise returns the process id. 
*/
static int sys_exec (const char *cmd_line){
  // UTA: who is the parent process?? is it the kernel ??  
  return process_execute(cmd_line); 
}

static bool sys_create(const char *file, unsigned int initial_size) {
  if (file == NULL) {
    sys_exit(-1);
  }
  return filesys_create(file, initial_size); 
}

static bool sys_remove(const char *file) {

  if (file == NULL) {
    sys_exit(-1);
  }
  
  return filesys_remove(file); 
}

static int sys_filesize(int fd)
{
  struct file *f = process_get_file(fd);

  if (f == NULL){
    return -1; 
  } else {
    return file_length(f); 
  }
  
}  

static int sys_read(int fd, void *buffer, unsigned size) {

  if (buffer == NULL) {
    sys_exit(-1); 
  }

  //for standard input
  if (fd == 0) {

    for (unsigned i; i < size; i++) {

      ((uint8_t *)buffer)[i] = input_getc();

    }

    return size; 

  } 

  //for file input
  struct file *f = get_file_from_fd_table(fd);

  if (f == NULL) {
    return -1; 
  }

  return file_read(f, buffer, size);    


}

static void sys_seek(int fd, unsigned position) {
  // change next byte to be read/written in fd to position. 

  struct file *f = get_file_from_fd_table(fd);
  
  if (f == NULL) {
    return -1; 
  }

  return file_seek(fd, position); 

}

static unsigned sys_tell(int fd) {
  
  struct file *f = get_file_from_fd_table(fd);
  
  // null-check assertion done by file_tell()

  return file_tell(fd); 
}

static void sys_close(int fd){
  struct file *f = get_file_from_fd_table(fd);
  
  // null-check assertion done by file_close()

  return file_close(fd); 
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