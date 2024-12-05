#include "userprog/syscall.h"
#include "process.h"
#include "filesys/file.h"
#include "vm/spt.h"
#include "vm/memorymappedfiles.h"
#include "vm/filemap.h"
#include "vm/frametable.h"

#define SYSTEM_CONSOLE 1
#define MAX_CONSOLE_WRITE_SIZE 512 
#define FIRST_FD 2
#define INITIAL_FD_SIZE 2
static struct lock file_lock;

static void sys_halt(void);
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
static void syscall_handler (struct intr_frame *f);

// Initializes the system call handler.
void
syscall_init (void) 
{
  struct thread *cur = thread_current();
  printf("%s\n", cur->name);
  cur->next_fd = FIRST_FD;
  child_parent_map_init();
  fd_table_init(cur);
  lock_init(&file_lock);
  frame_table_init();
  fm_table_init();
  mmap_table_init(cur);
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void get_arguments(struct intr_frame *f, void **args, int n) {
  for (int i = 0; i < n; i++) {
    void *arg_ptr = f->esp + 4 * (i + 1); // Address of the argument
    safe_access_page(arg_ptr, sizeof(void*));
    args[i] = *(void **) arg_ptr; 
  }  
}


static void
syscall_handler (struct intr_frame *f) 
{

  void *esp;
  //question: why didn't we consider the case for esp not being stored in esp because of the mode its in.

  esp = (f->cs & 0x3) == 0x3 ? f->esp : thread_current() ->saved_user_esp;
  thread_current()->saved_user_esp = esp;
  safe_access_page(esp, sizeof(void*));

  int syscall_number = *((int*)esp);
  switch(syscall_number){
    case SYS_HALT: {
      sys_halt();
      break; 
    }
    case SYS_EXIT:{
      void *args[1];
      get_arguments(f, args, 1);
      int status = (int) args[0];
      f->eax = status;
      sys_exit(status);
      
      break;
    }
    case SYS_WRITE:{
      void *args[3];
      get_arguments(f, args, 3);
      int fd = (int) args[0];
      unsigned size = (unsigned) args[2]; 
      safe_access_page(args[1], size);
      const void *buffer = (const void *) args[1];
      lock_acquire(&file_lock);
      f->eax = sys_write(fd, buffer, size);
      lock_release(&file_lock);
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
      safe_access_string(args[0]);
      const char *file = (const char *) args[0];
      pid_t pid = sys_exec(file);
      f->eax = (uint32_t) pid;
      break;
    }
    case SYS_CREATE:{
      void *args[2];
      get_arguments(f, args, 2);
      safe_access_string(args[0]);
      const char *file = (const char *) args[0];
      unsigned initial_size = (unsigned) args[1];
      lock_acquire(&file_lock);
      f->eax = sys_create(file, initial_size);
      lock_release(&file_lock);
    
      break;
    }
    case SYS_REMOVE:{
      void *args[1];
      get_arguments(f, args, 1);
      safe_access_string(args[0]);

      const char *file = (const char *) args[0];
      lock_acquire(&file_lock);
      f->eax = sys_remove(file);
      lock_release(&file_lock);
      break;
    }
    case SYS_OPEN:{
      void *args[1];
      get_arguments(f, args, 1);
      safe_access_string(args[0]);
      const char *file = (const char *) args[0];
      lock_acquire(&file_lock);
      f->eax = sys_open(file);
      lock_release(&file_lock);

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
      unsigned size = (unsigned) args[2];
      void *buffer = (void *) args[1];
      safe_access_page(args[1],size);
      lock_acquire(&file_lock);
      f->eax = sys_read(fd, buffer, size);
      lock_release(&file_lock);
      break;
    }


    case SYS_SEEK:{
      void *args[2];
      get_arguments(f, args, 2);
      int fd = (int) args[0];
      unsigned position = (unsigned) args[1];
      lock_acquire(&file_lock);
      sys_seek(fd, position);
      lock_release(&file_lock);

      break;
    }
    case SYS_TELL:{
      void *args[1];
      get_arguments(f, args, 1);
      int fd = (int) args[0];
      lock_acquire(&file_lock);
      f->eax = sys_tell(fd);
      lock_release(&file_lock);

      break;
    }
    case SYS_CLOSE:{
      void *args[1];
      get_arguments(f, args, 1);
      int fd = (int) args[0];
      lock_acquire(&file_lock);
      sys_close(fd);
      lock_release(&file_lock);

      break;
    }
    case SYS_MMAP:{
      void *args[2];
      get_arguments(f, args, 2);
      int fd = (int) args[0];
      void *addr = (void *) args[1];

      f->eax = sys_mmap(fd, addr);
      break;
    }
    case SYS_MUNMAP:{
      void *args[1];
      get_arguments(f, args, 1);
      mapid_t mapping_id = (mapid_t) args[0];
      sys_munmap(mapping_id);
      break;
    }
    default:
      sys_exit(-1);
  }
  
}

void sys_exit(int status) {

  // Update exit status in parent-child map
  struct thread *cur = thread_current();
  child_parent_map_find(cur->tid)->child_exit_status = status;

  printf("%s: exit(%i)\n", cur->name, status);

  thread_exit(); 
}
static int sys_write(int fd, const void *buffer, unsigned size){
  if (fd == SYSTEM_CONSOLE) {
    if (size <= MAX_CONSOLE_WRITE_SIZE) {
      // For small buffers, write all at once to avoid interleaving
      putbuf(buffer, size);
      return size;

    } else {
      // For large buffers, break it into chunks
      unsigned offset = 0;
      
      while (offset < size) {
        unsigned chunkSize = (size - offset) > MAX_CONSOLE_WRITE_SIZE ? MAX_CONSOLE_WRITE_SIZE : (size - offset);
        putbuf(buffer + offset, chunkSize);
        offset += chunkSize;
      }
      return offset; 
    }
    return 1;
    
  }

  struct file *file = fd_table_find(thread_current(), fd);
  if (file){
  
    off_t total_bytes_read = 0;
  
    for (int i = 0; i < size; i += PGSIZE) {
      void *pinned_page = frame_allocate_pinned();
      off_t read_bytes = total_bytes_read + PGSIZE > size ? size - total_bytes_read : PGSIZE;
      off_t bytes_read = file_read(file, pinned_page, read_bytes);

      memcpy(buffer + total_bytes_read, pinned_page, bytes_read);

      total_bytes_read += bytes_read;

      frame_free(pinned_page);
    }
  
    off_t bytes_written = file_write(file, buffer, size);
    
    return bytes_written;  
  }

  return -1;
}


static void sys_halt (void){
  shutdown_power_off();
}

static int sys_wait (pid_t child_pid){
  return process_wait(child_pid); 
}

/* 
   Executes a process and waits for it's ELF to be loaded. 
   Returns -1 if unsuccesful, otherwise returns the process id. 
*/
// static int sys_exec (const char *cmd_line){
  
//   if (cmd_line == NULL) {
//     return false;
//   }
  
//   int num_pages = strlen(cmd_line) / PGSIZE + 1;

//   void *temp_cmd_line = frame_allocate_multiple_pinned(num_pages);
//   ASSERT(temp_cmd_line);

//   size_t bytes_copied = strlcpy(temp_cmd_line, cmd_line, strlen(cmd_line) + 1);  

//   if (bytes_copied != strlen(cmd_line))
//   {
//     for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//       frame_free(temp_cmd_line + i);
//     }  
//     return false; 
//   }
  
//   bool result = process_execute(temp_cmd_line); 

//   for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//     frame_free(temp_cmd_line + i);
//   }  

//   return result; 
// }

static int sys_exec(const char *cmd_line) {
    if (cmd_line == NULL) {
        return -1;
    }

    // Allocate a single pinned page
    void *temp_cmd_line = frame_allocate_pinned();
    if (temp_cmd_line == NULL) {
        return -1;
    }

    // Copy the command line to the pinned page
    size_t bytes_copied = strlcpy(temp_cmd_line, cmd_line, strlen(cmd_line) + 1);

    // Check if the entire command line was copied
    if (bytes_copied != strlen(cmd_line)) {
        frame_free(temp_cmd_line);
        return -1;
    }

    // Execute the command line
    tid_t tid = process_execute(temp_cmd_line);

    // Free the pinned page
    frame_free(temp_cmd_line);

    return tid;
}

/* 
  Creates a file with the filename and initial_size
*/
// static bool sys_create(const char *file_name, unsigned int initial_size) {
  
//   if (file_name == NULL) {
//     return false;
//   }
//   int num_pages = strlen(file_name) / PGSIZE + 1;

//   void *temp_file_name = frame_allocate_multiple_pinned(num_pages);

//   ASSERT(temp_file_name);


//   // we copy file_name into a buffer to trigger a page fault first, outside of 
//   // the filesys call. 

//   size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);  

//   if (bytes_copied != strlen(file_name))
//   {
//     for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//       frame_free(temp_file_name + i);
//     }  
//     return false; 
//   }
  
//   bool result = filesys_create(temp_file_name, initial_size); 

//   for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//     frame_free(temp_file_name + i);
//   }  

//   return result; 
// }

static bool sys_create(const char *file_name, unsigned int initial_size) {
    if (file_name == NULL) {
        return false;
    }

    // Allocate a single pinned page
    void *temp_file_name = frame_allocate_pinned();
    if (temp_file_name == NULL) {
        return false;
    }

    // Copy the file name to the pinned page
    size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);

    // Check if the entire file name was copied
    if (bytes_copied != strlen(file_name)) {
        frame_free(temp_file_name);
        return false;
    }

    // Create the file
    bool result = filesys_create(temp_file_name, initial_size);

    // Free the pinned page
    frame_free(temp_file_name);

    return result;
}

// static bool sys_remove(const char *file_name) {
//   if (file_name == NULL) {
//     return false;
//   }

//   int num_pages = strlen(file_name) / PGSIZE + 1;

//   void *temp_file_name = frame_allocate_multiple_pinned(num_pages);
//   ASSERT(temp_file_name);

//   size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);  

//   if (bytes_copied != strlen(file_name))
//   {
//     for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//       frame_free(temp_file_name + i);
//     }  
//     return false; 
//   }
  
//   bool result = filesys_remove(temp_file_name); 

//   for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//     frame_free(temp_file_name + i);
//   }  

//   return result; 
// }

static bool sys_remove(const char *file_name) {
    if (file_name == NULL) {
        return false;
    }

    // Allocate a single pinned page
    void *temp_file_name = frame_allocate_pinned();
    if (temp_file_name == NULL) {
        return false;
    }

    // Copy the file name to the pinned page
    size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);

    // Check if the entire file name was copied
    if (bytes_copied != strlen(file_name)) {
        frame_free(temp_file_name);
        return false;
    }

    // Remove the file
    bool result = filesys_remove(temp_file_name);

    // Free the pinned page
    frame_free(temp_file_name);

    return result;
}

static int sys_filesize(int fd)
{
  struct file *file = fd_table_find(thread_current(), fd);

  if (file == NULL){
    return -1; 
  } else {
    return file_length(file); 
  }
  
}  

static int sys_read(int fd, void *buffer, unsigned size) {

  if (buffer == NULL) {
    return -1;
  }

  // For standard input
  if (fd == 0) {

    for (int i = 0; i < size; i++) {

      ((uint8_t *)buffer)[i] = input_getc();

    }

    return size; 

  } 

  // For file input
  struct file *file = fd_table_find(thread_current(), fd);

  if (file == NULL) {
    return -1; 
  }
  off_t total_bytes_read = 0;
  
  for (int i = 0; i < size; i += PGSIZE) {
    void *pinned_page = frame_allocate_pinned();
    off_t read_bytes = total_bytes_read + PGSIZE > size ? size - total_bytes_read : PGSIZE;
    off_t bytes_read = file_read(file, pinned_page, read_bytes);

    memcpy(buffer + total_bytes_read, pinned_page, bytes_read);

    total_bytes_read += bytes_read;

    frame_free(pinned_page);
  }
  return total_bytes_read;    
}
static void sys_seek(int fd, unsigned position) {
  // Change next byte to be read/written in fd to position. 

  struct file *f = fd_table_find(thread_current(), fd);
  file_seek(f, position); 

}

static unsigned sys_tell(int fd) {
  
  struct file *file = fd_table_find(thread_current(), fd);

  if (file == NULL){
    return -1; 
  }

  // File_tell is specific to the file, not the inode. 
  // No locks needed.
  off_t next_byte = file_tell(file);

  return next_byte;
}

static void sys_close(int fd){
  struct file *f = fd_table_find(thread_current(), fd);
  if (f != NULL){
    // Deletes the entry and closes the file.
    fd_table_delete(thread_current(), fd);
  }
}

// static int sys_open(const char *file_name){
 
//   struct thread* cur = thread_current();
  
//   if (file_name == NULL) {
//     return false;
//   }

//   int num_pages = strlen(file_name) / PGSIZE + 1;


//   void *temp_file_name = frame_allocate_multiple_pinned(num_pages);

//   ASSERT(temp_file_name);

//   // we copy file_name into a buffer to trigger a page fault first, outside of 
//   // the filesys call. 

//   size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);  

//   if (bytes_copied != strlen(file_name))
//   {
//     for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//       frame_free(temp_file_name + i);
//     }  

//     return false; 
//   }

//   struct file *file = filesys_open(temp_file_name);

//     for (size_t i = 0; i < num_pages*PGSIZE; i += PGSIZE) {
//     frame_free(temp_file_name + i);
//   }
  

//   if (file == NULL){

//     return -1;
//   } 
//   return fd_table_insert(cur, file);  
// }

static int sys_open(const char *file_name) {
    if (file_name == NULL) {
        return -1;
    }

    // Allocate a single pinned page
    void *temp_file_name = frame_allocate_pinned();
    if (temp_file_name == NULL) {
        return -1;
    }

    // Copy the file name to the pinned page
    size_t bytes_copied = strlcpy(temp_file_name, file_name, strlen(file_name) + 1);

    // Check if the entire file name was copied
    if (bytes_copied != strlen(file_name)) {
        frame_free(temp_file_name);
        return -1;
    }

    // Open the file
    struct file *file = filesys_open(temp_file_name);

    // Free the pinned page
    frame_free(temp_file_name);

    if (file == NULL) {
        return -1;
    }

    // Insert the file into the file descriptor table
    return fd_table_insert(thread_current(), file);
}

/* 
  Checks if memory can be accessed, if not, 
  terminates current process and frees its resources
*/
void
safe_access_page(void *pointer, unsigned size){
  void *endOfData = pointer + size;  
  for (void *esp = pg_round_down(pointer); esp <= endOfData; esp += PGSIZE){
    if (esp != NULL && 
      is_user_vaddr(esp) && // Valid user address
      (pagedir_get_page(thread_current()->pagedir, esp) != NULL  // Points to mapped virtual memory
      || spt_lookup(thread_current(), pg_round_down(esp)))
      )
      return;
    else{
      sys_exit(-1);
    }
  }
}

/*
  Safe memory access for string. Since we can't know the size of the string without accessing each byte
  We will have to iterate over each byte at a time and check if its a valid user address.
*/
void
safe_access_string(char *pointer){
  while (true){
    if (pointer != NULL && 
      is_user_vaddr(pointer) && // Valid user address
      pagedir_get_page(thread_current()->pagedir, pointer) != NULL) // Points to mapped virtual memory
      return;
    else{
      sys_exit(-1);
    }
    if (*pointer == '\0'){
      break;
    }
    pointer++;
  }
}

void sys_munmap(mapid_t mapping_id) {

    struct thread *cur = thread_current();
    struct mmap_entry *entry = mmap_lookup(cur, mapping_id);

    if (!entry) return;

    
    size_t remaining_bytes = entry->length;

    // we loop through all the pages that make this memory mapped region
    for (void *current_addr = entry->vaddr; current_addr < entry->vaddr + entry->length; current_addr += PGSIZE) {
        struct spte *spte = spt_lookup(cur, current_addr);
        ASSERT(spte->type == PAGE_FILE);

          // we check for a dirty write - if theres a dirty write then we write back to the file
          if (pagedir_is_dirty(cur->pagedir, spte->upage)) {
              remaining_bytes -= file_write_at(SPTE_FILE(spte, file), spte->upage, SPTE_FILE(spte, read_bytes), SPTE_FILE(spte, offset));
          }

        
        // printf("unmapping memory: %x\n", current_addr);
        spt_delete(cur, current_addr);
    }

    mmap_remove(cur, mapping_id);
}

static bool validate_mmap_input(int fd, void *addr) {

    //check page allignmenet
    if (addr == NULL  || pg_ofs(addr) != 0) {
        return false;
    }

    struct thread *cur = thread_current();

    if (addr >= PHYS_BASE || spt_lookup(cur, addr) != NULL) {
        return false;
    }

    return true;
} 

mapid_t sys_mmap(int fd, void *addr) {   
    struct thread *cur = thread_current();

    /* 
      Address must be page aligned 
      File descriptor must be valid, ie not the console
    */
    if (addr == NULL  || pg_ofs(addr) != 0 || fd < 2) {
      return -1;
    }

    /* 
      fd must point to a valid file.
    */
    struct file *file = fd_table_find(cur, fd);
    if (!file) {
      return -1;
    }
    lock_acquire(&file_lock);
    struct file *file_copy = file_reopen(file);
    lock_release(&file_lock);
    off_t f_length = file_length(file);

    // Check if any page in the range is already mapped to an executable or mapped files
    for (off_t offset = 0; offset < f_length; offset += PGSIZE) { 
        size_t bytes_remaining = f_length - offset;
        size_t page_read_bytes = bytes_remaining < PGSIZE ? bytes_remaining : PGSIZE;
        size_t page_zero_bytes = PGSIZE - page_read_bytes;
        void * vaddr = addr + offset;
        if (spt_lookup(cur, vaddr) != NULL) {
            return -1;
        }
        // If the address is in the stack, return -1
        if (vaddr < PHYS_BASE && vaddr >= PHYS_BASE - MAX_STACK_SIZE){
            return -1;
        }
    }
    void *current_addr = addr;
    off_t offset = 0;
    struct mmap_entry *entry = mmap_insert(cur, cur->next_mapping_id, file_copy, addr, f_length);
    

    // Add pages to supplemental page table
    while (f_length > 0) {
        size_t read_bytes = f_length < PGSIZE ? f_length : PGSIZE;
        size_t zero_bytes = PGSIZE - read_bytes;
        struct spte *spte = spt_create_file_entry(current_addr, file_copy, offset, read_bytes, zero_bytes, true);
        spt_insert(cur, spte);
        // printf("Mapping memory: %x\n", current_addr);
        current_addr += PGSIZE;
        offset += read_bytes;
        f_length -= read_bytes;
    }

    return cur->next_mapping_id++;
}




