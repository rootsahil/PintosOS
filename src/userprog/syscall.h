#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "devices/shutdown.h"
#include "userprog/pagedir.h"
#include "threads/vaddr.h"
#include "threads/thread.h"
#include "userprog/child_parent_map.h"
#include "lib/user/syscall.h"
#include "hash.h"
#include "threads/synch.h"
#include "filesys/file.h"
#include "filesys/inode.h"
#include "devices/input.h"
#include "vm/frametable.h"


void syscall_init (void);
void safe_access_string(char *pointer);
void safe_access_page(void *pointer, unsigned size);

static void syscall_handler (struct intr_frame *);

static void sys_halt(void);

void sys_exit(int status);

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

#endif /* userprog/syscall.h */
