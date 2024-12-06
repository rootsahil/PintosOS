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

struct lock file_lock;

void safe_access_string(char *pointer);
void safe_access_page(void *pointer, unsigned size);

void sys_exit(int status);

void sys_munmap(mapid_t mapping_id);

mapid_t sys_mmap(int fd, void *addr);

#endif /* userprog/syscall.h */
