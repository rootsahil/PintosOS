#include "userprog/syscall.h"

#define SYSTEM_CONSOLE 1
#define MAX_CONSOLE_WRITE_SIZE 512 
#define FIRST_FD 2
#define INITIAL_FD_SIZE 2

static unsigned file_hash_func (const struct hash_elem *e, void *aux);
static unsigned file_less_func (const struct hash_elem *a, 
                                const struct hash_elem *b,
                                void *aux);
static struct file* get_file(int fd);
static void syscall_handler (struct intr_frame *);
static void sys_halt(void);

static void sys_exit(int status);

static pid_t sys_exec(const char *cmd_line);

static int sys_wait(pid_t pid);

static bool sys_create(const char *file_name, unsigned initial_size);

static bool sys_remove(const char *file_name);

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
  struct thread *cur = thread_current();

  cur->next_fd = FIRST_FD;
  child_parent_map_init();
  hash_init(&cur->fd_table, file_hash_func, file_less_func, NULL);
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}
static void get_arguments(struct intr_frame *f, void **args, int n) {
  // printf("GETTING ARGS\n");
  for (int i = 0; i < n; i++) {
    void *arg_ptr = f->esp + 4 * (i + 1);
    safe_access(arg_ptr);
    args[i] = *(void **) arg_ptr; 
  }  
}


static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  safe_access(f->esp);

  int syscall_number = *((int*)f->esp);
  
  switch(syscall_number){
    case SYS_HALT: {
      sys_halt();
      break; 
    }
    case SYS_EXIT:{
      void *args[1];
      get_arguments(f, args, 1);
      int status = (int) args[0];
      sys_exit(status);
      
      break;
    }
    case SYS_WRITE:{
      void *args[3];
      get_arguments(f, args, 3);
      int fd = (int) args[0];
      safe_access(args[1]);
      const void *buffer = (const void *) args[1];
      unsigned size = (unsigned) args[2]; 
      f->eax = sys_write(fd, buffer, size);
  
      break;
    }
    case SYS_WAIT:{
      void *args[1];
      get_arguments(f, args, 1);
      int pid = (int)args[0];
      f->eax = sys_wait(pid);
  
      break;
    }
    case SYS_EXEC:{
      void *args[1];
      get_arguments(f, args, 1);
      safe_access(args[0]);
      const char *file = (const char *) args[0];
      f->eax = (uint32_t) sys_exec(file);
    
      break;
    }
    case SYS_CREATE:{
      void *args[2];
      get_arguments(f, args, 2);
      // printf("CREATE\n");
      //   hex_dump(f->esp, f->esp, PHYS_BASE - f->esp, true);
      //   hex_dump(args, args, 8, true);
      safe_access(args[0]);
      const char *file = (const char *) args[0];
      // printf("FILE: %s\n", file);
      unsigned initial_size = (unsigned) args[1];
      f->eax = sys_create(file, initial_size);
    
      break;
    }
    case SYS_REMOVE:{
      void *args[1];
      get_arguments(f, args, 1);
      safe_access(args[0]);

      const char *file = (const char *) args[0];
      f->eax = sys_remove(file);
      
      break;
    }
    case SYS_OPEN:{
      void *args[1];
      get_arguments(f, args, 1);
      safe_access(args[0]);
      const char *file = (const char *) args[0];
      f->eax = sys_open(file);
      
      break;
    }
    case SYS_FILESIZE:{
      void *args[1];
      get_arguments(f, args, 1);
      int fd = (int) args[0];
      f->eax = sys_filesize(fd);
    
      break;
    }
    case SYS_READ:{
      void *args[3];
      get_arguments(f, args, 3);
      int fd = (int) args[0];
      safe_access(args[1]);
      void *buffer = (void *) args[1];
      unsigned size = (unsigned) args[2];
      f->eax = sys_read(fd, buffer, size);
      
      break;
    }
    case SYS_SEEK:{
      void *args[2];
      get_arguments(f, args, 2);
      int fd = (int) args[0];
      safe_access(args[1]);
      unsigned position = *(unsigned*) args[1];
      sys_seek(fd, position);
    
      break;
    }
    case SYS_TELL:{
      void *args[1];
      get_arguments(f, args, 1);
      int fd = (int) args[0];
      f->eax = sys_tell(fd);
      
      break;
    }
    case SYS_CLOSE:{
      void *args[1];
      get_arguments(f, args, 1);
      int fd = (int) args[0];
      sys_close(fd);
      break;
    }
    default:
      sys_exit(-1);
  }
}
static void sys_exit(int status) {
  //use child parent map to update exit status
  struct thread *cur = thread_current();
  child_parent_map_find(cur->tid)->child_exit_status = status;
  printf("%s: exit(%i)\n", cur->name, status);

  // struct hash_iterator i;
  // hash_first(&i, &cur->fd_table);
  // while (hash_next (&i))
  // {
  //   struct file_entry *f_entry = hash_entry(hash_cur(&i), struct file_entry, hash_elem);
  //   file_allow_write(f_entry->file);
  // }
  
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
  //TODO - further fds
  struct file* file = get_file(fd);
  if (file){
    int bytes_written = file_write(file, buffer, size);
    return bytes_written;  
  }
  return -1;
}

/* 
  Turns off pintos ?  lol
*/
static void sys_halt (void){
  // TODO: does power off close all open files? 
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

/* 
  Creates a file with the filename and initial_size
*/
static bool sys_create(const char *file_name, unsigned int initial_size) {
  if (file_name == NULL) {
    sys_exit(-1);
  }
  return filesys_create(file_name, initial_size); 
}

static bool sys_remove(const char *file_name) {

  if (file_name == NULL) {
    sys_exit(-1);
  }
  /*
    Implement UNIX remove semantics
    Will only remove the file once all processes have closed their file descriptor for this file.
    A file may be opened by many processes.
    We need to keep track file_name -> List of processes
    Could possibly use a hashtable 
    TODO 
  */ 
  struct file_entry f_entry;
  return filesys_remove(file_name); 
}

static int sys_filesize(int fd)
{
  struct file *f = get_file(fd);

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
  struct file *f = get_file(fd);

  if (f == NULL) {
    return -1; 
  }

  return file_read(f, buffer, size);    

}

static void sys_seek(int fd, unsigned position) {
  // change next byte to be read/written in fd to position. 

  struct file *f = get_file(fd);
  
  // if (f == NULL) {
  //   return -1; 
  // }

  return file_seek(fd, position); 

}

static unsigned sys_tell(int fd) {
  
  struct file *f = get_file(fd);
  if (f == NULL){
    return -1;
  }

  // null-check assertion done by file_tell()

  return file_tell(fd); 
}

static void sys_close(int fd){
  struct file *f = get_file(fd);
  if (f){
    file_close(fd); 
  }
}
static int sys_open(const char *file_name){
  struct thread* cur = thread_current();
  if (file_name == NULL)
    return -1;
  struct file *file = filesys_open(file_name);
  safe_access(file);
  // file_deny_write(file);
  int fd = cur->next_fd++;  

  int index = fd - FIRST_FD;

  struct file_entry *f_entry = malloc(sizeof(struct file_entry));
  f_entry->fd = fd; 
  f_entry->file = file;
  f_entry->file_name = malloc(sizeof (char *));
  strlcpy(f_entry->file_name, file_name, PGSIZE);
  // Add file to fd table;
  hash_insert(&cur->fd_table, &f_entry->hash_elem);
  
}


/*checks if memory can be accessed, if not, 
terminates current process and frees its resources*/
void
safe_access(void *pointer){
  if (pointer != NULL && 
      is_user_vaddr(pointer) && // Valid user address
      pagedir_get_page(thread_current()->pagedir, pointer) != NULL) // points to mapped virtual memory
      return;
  // TODO: release lock and free memory 
  sys_exit(-1);
  //thread_exit will release all locks, and then calls 
  //process_exit, which frees the page
}

static unsigned file_hash_func (const struct hash_elem *e, void *aux UNUSED){
  struct file_entry *file_entry = hash_entry(e, struct file_entry, hash_elem);
  return hash_string(file_entry->file_name);
}

static unsigned file_less_func (const struct hash_elem *a, 
                                const struct hash_elem *b,
                                void *aux UNUSED)
{
  struct file_entry* f_a = hash_entry(a, struct file_entry, hash_elem);
  struct file_entry* f_b = hash_entry(b, struct file_entry, hash_elem);
  return f_a->fd < f_b->fd;
}

static struct file* get_file(int fd){
  struct file_entry f_entry;
  f_entry.fd = fd;

  struct hash_elem *elem = hash_find(&thread_current()->fd_table, &f_entry.hash_elem);
  if (elem != NULL){
    struct file_entry *f_entry = hash_entry(elem, struct file_entry, hash_elem);

    return f_entry->file;
  }
  return NULL;
}