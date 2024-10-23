// #define DEBUG
#include "threads/thread.h"
#include <debug.h>
#include <stddef.h>
#include <random.h>
#include <stdio.h>
#include <string.h>
#include <list.h>
#include <utils.h>
#include "threads/flags.h"
#include "threads/interrupt.h"
#include "threads/intr-stubs.h"
#include "threads/palloc.h"
#include "threads/switch.h"
#include "threads/synch.h"
#include "threads/vaddr.h"
#include "lib/fixed-point.h"
#ifdef USERPROG
#include "userprog/process.h"
#endif

/* Random value for struct thread's `magic' member.
   Used to detect stack overflow.  See the big comment at the top
   of thread.h for details. */
#define THREAD_MAGIC 0xcd6abf4b

/* List of processes in THREAD_READY state, that is, processes
   that are ready to run but not actually running. */
static struct lock lock_ready_list;
struct list ready_list;

/* List of all processes.  Processes are added to this list
   when they are first scheduled and removed when they exit. */
static struct list all_list;

/* Idle thread. */
static struct thread *idle_thread;

/* Initial thread, the thread running init.c:main(). */
static struct thread *initial_thread;

/* Lock used by allocate_tid(). */
static struct lock tid_lock;

/* Stack frame for kernel_thread(). */
struct kernel_thread_frame 
  {
    void *eip;                  /* Return address. */
    thread_func *function;      /* Function to call. */
    void *aux;                  /* Auxiliary data for function. */
  };

/* Statistics. */
static long long idle_ticks;    /* # of timer ticks spent idle. */
static long long kernel_ticks;  /* # of timer ticks in kernel threads. */
static long long user_ticks;    /* # of timer ticks in user programs. */

/* Scheduling. */
#define TIME_SLICE 4            /* # of timer ticks to give each thread. */
static unsigned thread_ticks;   /* # of timer ticks since last yield. */

/* If false (default), use round-robin scheduler.
   If true, use multi-level feedback queue scheduler.
   Controlled by kernel command-line option "-mlfqs". */
bool thread_mlfqs;
int load_avg;

static void kernel_thread (thread_func *, void *aux);

static void idle (void *aux UNUSED);
static struct thread *running_thread (void);
static struct thread *next_thread_to_run (void);
static void init_thread (struct thread *, const char *name, int priority, int parent_recent_cpu, int parent_niceness);
static bool is_thread (struct thread *) UNUSED;
static void *alloc_frame (struct thread *, size_t size);
static void schedule (void);
void thread_schedule_tail (struct thread *prev);
static tid_t allocate_tid (void);
static void add_to_ready_list(struct thread *t);
static void print_ready_list (void);


//the global variable for the load average for BSD Scheduler

/* Initializes the threading system by transforming the code
   that's currently running into a thread.  This can't work in
   general and it is possible in this case only because loader.S
   was careful to put the bottom of the stack at a page boundary.

   Also initializes the run queue and the tid lock.

   After calling this function, be sure to initialize the page
   allocator before trying to create any threads with
   thread_create().

   It is not safe to call thread_current() until this function
   finishes. */
void
thread_init (void) 
{
  ASSERT (intr_get_level () == INTR_OFF);

  lock_init (&tid_lock);
  list_init (&ready_list);
  list_init (&all_list);  
  lock_init (&lock_ready_list);
  /* Set up a thread structure for the running thread. */
  initial_thread = running_thread ();
	//Initilaiszing to 0 using fixed-point representaion
  load_avg = int_to_fp(0);
  // PRINT("Initial load average: %i\n", load_avg);

  init_thread (initial_thread, "main", PRI_DEFAULT, 0, 0);
  initial_thread->status = THREAD_RUNNING;
  initial_thread->tid = allocate_tid ();
  initial_thread->nice = 0;
  initial_thread->recent_cpu = 0;
}

/* Starts preemptive thread scheduling by enabling interrupts.
   Also creates the idle thread. */
void
thread_start (void) 
{
  /* Create the idle thread. */
  struct semaphore idle_started;
  sema_init (&idle_started, 0);
  thread_create ("idle", PRI_MIN, idle, &idle_started);

  /* Start preemptive thread scheduling. */
  intr_enable ();

  /* Wait for the idle thread to initialize idle_thread. */
  sema_down (&idle_started);
}

/* Returns the number of threads currently in the ready list. 
   Disables interrupts to avoid any race-conditions on the ready list. */
size_t
threads_ready (void)
{
  enum intr_level old_level = intr_disable ();
  size_t ready_thread_count = list_size (&ready_list);
  intr_set_level (old_level);
  return ready_thread_count;
}

/* Called by the timer interrupt handler at each timer tick.
   Thus, this function runs in an external interrupt context. */
void
thread_tick (void) 
{
  struct thread *t = thread_current ();

  /* Update statistics. */
  if (t == idle_thread)
    idle_ticks++;
#ifdef USERPROG
  else if (t->pagedir != NULL)
    user_ticks++;
#endif
  else
    kernel_ticks++;

  /* Enforce preemption. */
  if (++thread_ticks >= TIME_SLICE)
    intr_yield_on_return ();
}

/* Prints thread statistics. */
void
thread_print_stats (void) 
{
  printf ("Thread: %lld idle ticks, %lld kernel ticks, %lld user ticks\n",
          idle_ticks, kernel_ticks, user_ticks);
}

/* Creates a new kernel thread named NAME with the given initial
   PRIORITY, which executes FUNCTION passing AUX as the argument,
   and adds it to the ready queue.  Returns the thread identifier
   for the new thread, or TID_ERROR if creation fails.

   If thread_start() has been called, then the new thread may be
   scheduled before thread_create() returns.  It could even exit
   before thread_create() returns.  Contrariwise, the original
   thread may run for any amount of time before the new thread is
   scheduled.  Use a semaphore or some other form of
   synchronization if you need to ensure ordering.

   The code provided sets the new thread's `priority' member to
   PRIORITY, but no actual priority scheduling is implemented.
   Priority scheduling is the goal of Problem 1-3. */
tid_t
thread_create (const char *name, int priority,
               thread_func *function, void *aux) 
{
  struct thread *t;
  struct kernel_thread_frame *kf;
  struct switch_entry_frame *ef;
  struct switch_threads_frame *sf;
  tid_t tid;
  enum intr_level old_level;

  ASSERT (function != NULL);

  /* Allocate thread. */
  t = palloc_get_page (PAL_ZERO);
  if (t == NULL)
    return TID_ERROR;

  /* Initialize thread. */
  init_thread (t, name, priority, thread_current()->recent_cpu, thread_get_nice());
  tid = t->tid = allocate_tid ();
  /* Prepare thread for first run by initializing its stack.
     Do this atomically so intermediate values for the 'stack' 
     member cannot be observed. */
  old_level = intr_disable ();

  /* Stack frame for kernel_thread(). */
  kf = alloc_frame (t, sizeof *kf);
  kf->eip = NULL;
  kf->function = function;
  kf->aux = aux;

  /* Stack frame for switch_entry(). */
  ef = alloc_frame (t, sizeof *ef);
  ef->eip = (void (*) (void)) kernel_thread;

  /* Stack frame for switch_threads(). */
  sf = alloc_frame (t, sizeof *sf);
  sf->eip = switch_entry;
  sf->ebp = 0;

  intr_set_level (old_level);

  /* Add to run queue. */
  thread_unblock (t);
  PRINT("Attempting to yield %s, from %s", t->name, thread_current()->name);
  yield_to_highest_thread(t);

  return tid;
}

/* Puts the current thread to sleep.  It will not be scheduled
   again until awoken by thread_unblock().

   This function must be called with interrupts turned off.  It
   is usually a better idea to use one of the synchronization
   primitives in synch.h. */
void
thread_block (void) 
{
  ASSERT (!intr_context ());
  ASSERT (intr_get_level () == INTR_OFF);
  thread_current ()->status = THREAD_BLOCKED;
  schedule ();
}

/* Transitions a blocked thread T to the ready-to-run state.
   This is an error if T is not blocked.  (Use thread_yield() to
   make the running thread ready.)

   This function does not preempt the running thread.  This can
   be important: if the caller had disabled interrupts itself,
   it may expect that it can atomically unblock a thread and
   update other data. */
void
thread_unblock (struct thread *t) 
{
  enum intr_level old_level;

  ASSERT (is_thread (t));
  old_level = intr_disable ();
  ASSERT (t->status == THREAD_BLOCKED);
  add_to_ready_list(t);
  t->status = THREAD_READY;
  intr_set_level (old_level);
}

/* Returns the name of the running thread. */
const char *
thread_name (void) 
{
  return thread_current ()->name;
}

/* Returns the running thread.
   This is running_thread() plus a couple of sanity checks.
   See the big comment at the top of thread.h for details. */
struct thread *
thread_current (void) 
{
  struct thread *t = running_thread ();
  
  /* Make sure T is really a thread.
     If either of these assertions fire, then your thread may
     have overflowed its stack.  Each thread has less than 4 kB
     of stack, so a few big automatic arrays or moderate
     recursion can cause stack overflow. */
  ASSERT (is_thread (t));
  ASSERT (t->status == THREAD_RUNNING);

  return t;
}

/* Returns the running thread's tid. */
tid_t
thread_tid (void) 
{
  return thread_current ()->tid;
}

/* Deschedules the current thread and destroys it.  Never
   returns to the caller. */
void
thread_exit (void) 
{
  ASSERT (!intr_context ());

#ifdef USERPROG
  process_exit ();
#endif

  /* Remove thread from all threads list, set our status to dying,
     and schedule another process.  That process will destroy us
     when it calls thread_schedule_tail(). */
  intr_disable ();
  struct thread *t = thread_current();
  while (!list_empty(&t->locks_acquired)) {
    struct lock *lock_to_release = list_entry(list_front(&t->locks_acquired), struct lock, elem);
    lock_release(lock_to_release);
  }
  
  list_remove (&thread_current()->allelem);
  thread_current ()->status = THREAD_DYING;
  schedule ();
  NOT_REACHED ();
}

/* Yields the CPU.  The current thread is not put to sleep and
   may be scheduled again immediately at the scheduler's whim. */
void
thread_yield (void) 
{
  struct thread *cur = thread_current ();
  enum intr_level old_level;
  
  ASSERT (!intr_context ());

  old_level = intr_disable ();

  if (cur != idle_thread) 
      add_to_ready_list(cur);
  cur->status = THREAD_READY;
  cur->elem_list = &ready_list;
  schedule ();
  
  intr_set_level (old_level);
}

/* Invoke function 'func' on all threads, passing along 'aux'.
   This function must be called with interrupts off. */
void
thread_foreach (thread_action_func *func, void *aux)
{
  struct list_elem *e;

  ASSERT (intr_get_level () == INTR_OFF);

  for (e = list_begin (&all_list); e != list_end (&all_list);
       e = list_next (e))
    {
      struct thread *t = list_entry (e, struct thread, allelem);
      func (t, aux);
    }
}

/* 
   Sets the current thread's priority to NEW_PRIORITY. Also yields the current
   thread if it no longer has the highest priority
*/
void
thread_set_priority (int new_priority) 
{
  if (thread_mlfqs){
    return;
  }
  struct thread *cur = thread_current();
  int old_priority = get_priority(cur);
  cur->priority = new_priority;

  /* 
     If the thread's priority changes, we should recalculate donations and
     Resort the list that the thread is in.
     This covers both cases:
     1. If the thread's priority decreases or
     2. The thread's priority increases.
  */ 
  print_ready_list ();
  if (get_priority(cur) != old_priority){
    PRINT ("%s %i %i\n", cur->name, get_priority(cur), old_priority);
    sort_thread_in_list(cur);
    donate_priority(cur);
  }
  print_ready_list ();
  if (!list_empty(&ready_list)){ 
    struct thread *t_front = list_entry(list_front(&ready_list), struct thread, elem);
    /* 
       If the current thread no longer has the strictly highest priority, 
       we yield it. 
     */
    PRINT ("Yielding %s\n", cur->name);
    yield_to_highest_thread(t_front);
  }
}

/* Returns the current thread's priority. */
int
thread_get_priority (void) 
{
  if (thread_mlfqs) {
    return thread_current ()->priority;
  }
  int effective_priority = MAX (thread_current ()->priority, thread_current ()->highest_donated_priority);
  return effective_priority;
}
int
get_priority (struct thread *t) 
{
  int effective_priority = MAX (t->priority, t->highest_donated_priority);
  return effective_priority;
}

//updating thread priority

void thread_update_priority(struct thread *t, void *aux) {
  // enum intr_level old_level = intr_disable(); // added disable
  if (t != idle_thread) {
    //calculate recent cpu from scratch 
    int new_priority = fp_to_int_round_to_zero(fp_sub_int(int_to_fp(PRI_MAX) - (fp_div_int((t->recent_cpu), 4)), (2 * t -> nice)));

    if (new_priority > PRI_MAX) {
      new_priority = PRI_MAX;
    }
    if (new_priority < PRI_MIN) {
      new_priority = PRI_MIN;
    }

    t -> priority = new_priority;

    // if (t == thread_current() && !list_empty(&ready_list)) {
    // 	struct thread *highest_priority_ready_thread = list_entry(list_front(&ready_list), struct thread, elem);
    // 	if (t -> priority < highest_priority_ready_thread -> priority) {
    // 		thread_yield();
    // 	}
    // }
  }

}

/* Sets the current thread's nice value to NICE. */
void
thread_set_nice (int nice)
{
  enum intr_level old_level = intr_disable();

  struct thread *current_thread = thread_current();
  current_thread -> nice = nice;

  thread_update_priority(current_thread, NULL);

  if (!list_empty(&ready_list)) {
    if (current_thread -> priority < list_entry(list_front(&ready_list), struct thread, elem) -> priority) {
      thread_yield();
    }
  }

  intr_set_level(old_level);

}

/* Returns the current thread's nice value. */
int
thread_get_nice (void)
{
  /* Not yet implemented. */
  return thread_current() -> nice;
}


void calculate_load_avg(void) {

  int size_of_ready_list = list_size(&ready_list);

  if (thread_current() != idle_thread) {
	    size_of_ready_list++;
	} else {
    size_of_ready_list = 0; // idle thread running indicates no ready threads.
  }

	int first_part  = fp_div_int(fp_mul_int(load_avg, 59), 60);
	int second_part = fp_div_int(int_to_fp(size_of_ready_list), 60);

	load_avg = fp_add(first_part, second_part);

}

/* Returns 100 times the system load average. */
int
thread_get_load_avg (void) 
{
	return fp_to_int_nearest(fp_mul_int(load_avg, 100));
}

/* Returns 100 times the current thread's recent_cpu value. */
int
thread_get_recent_cpu (void)
{
  // calculate from scratch 
  return fp_to_int_nearest(fp_mul_int((thread_current()->recent_cpu), 100));
}



/* Idle thread.  Executes when no other thread is ready to run.

   The idle thread is initially put on the ready list by
   thread_start().  It will be scheduled once initially, at which
   point it initializes idle_thread, "up"s the semaphore passed
   to it to enable thread_start() to continue, and immediately
   blocks.  After that, the idle thread never appears in the
   ready list.  It is returned by next_thread_to_run() as a
   special case when the ready list is empty. */
static void
idle (void *idle_started_ UNUSED) 
{
  struct semaphore *idle_started = idle_started_;
  idle_thread = thread_current ();
  sema_up (idle_started);

  for (;;) 
    {
      /* Let someone else run. */
      intr_disable ();
      thread_block ();

      /* Re-enable interrupts and wait for the next one.

         The `sti' instruction disables interrupts until the
         completion of the next instruction, so these two
         instructions are executed atomically.  This atomicity is
         important; otherwise, an interrupt could be handled
         between re-enabling interrupts and waiting for the next
         one to occur, wasting as much as one clock tick worth of
         time.

         See [IA32-v2a] "HLT", [IA32-v2b] "STI", and [IA32-v3a]
         7.11.1 "HLT Instruction". */
      asm volatile ("sti; hlt" : : : "memory");
    }
}

/* Function used as the basis for a kernel thread. */
static void
kernel_thread (thread_func *function, void *aux) 
{
  ASSERT (function != NULL);
  PRINT ("Entering thread %s\n", thread_current()->name);
  print_ready_list ();
  intr_enable ();       /* The scheduler runs with interrupts off. */
  function (aux);       /* Execute the thread function. */
  thread_exit ();       /* If function() returns, kill the thread. */
}

/* Returns the running thread. */
struct thread *
running_thread (void) 
{
  uint32_t *esp;

  /* Copy the CPU's stack pointer into `esp', and then round that
     down to the start of a page.  Because `struct thread' is
     always at the beginning of a page and the stack pointer is
     somewhere in the middle, this locates the curent thread. */
  asm ("mov %%esp, %0" : "=g" (esp));
  return pg_round_down (esp);
}

/* Returns true if T appears to point to a valid thread. */
static bool
is_thread (struct thread *t)
{
  return t != NULL && t->magic == THREAD_MAGIC;
}

/* Does basic initialization of T as a blocked thread named
   NAME. 
   Sets the highest donated priority of a thread to -1, indicating no donations
   has been made.
   */
static void
init_thread (struct thread *t, const char *name, int priority, int parent_recent_cpu, int parent_niceness)
{
  enum intr_level old_level;

  ASSERT (t != NULL);
  ASSERT (PRI_MIN <= priority && priority <= PRI_MAX);
  ASSERT (name != NULL);
  memset (t, 0, sizeof *t);
  PRINT("Initialising %s\n", name);
  t->status = THREAD_BLOCKED;
  strlcpy (t->name, name, sizeof t->name);
  t->stack = (uint8_t *) t + PGSIZE;
  t->recent_cpu = parent_recent_cpu;
  t->nice = parent_niceness;
  if (!thread_mlfqs){
    t->priority = priority;}
  else {
    t-> priority = fp_to_int_round_to_zero(fp_sub_int(int_to_fp(PRI_MAX) - (fp_div_int((t->recent_cpu), 4)), (2 * t -> nice)));
    PRINT("Priority %i\n", t->priority);
  }
  t->highest_donated_priority = PRI_NO_DONATIONS;
  list_init(&t->locks_acquired);
  sema_init(&t->read_write_priority_sema, 0);
  t->magic = THREAD_MAGIC;
  t->wait_for_lock = NULL;
  t->elem_list = NULL;
  sema_init(&t->timer_sema, 0);
  old_level = intr_disable ();
  list_push_back (&all_list, &t->allelem);
  intr_set_level (old_level);
}

/* Allocates a SIZE-byte frame at the top of thread T's stack and
   returns a pointer to the frame's base. */
static void *
alloc_frame (struct thread *t, size_t size) 
{
  /* Stack data is always allocated in word-size units. */
  ASSERT (is_thread (t));
  ASSERT (size % sizeof (uint32_t) == 0);

  t->stack -= size;
  return t->stack;
}

/* Chooses and returns the next thread to be scheduled.  Should
   return a thread from the run queue, unless the run queue is
   empty.  (If the running thread can continue running, then it
   will be in the run queue.)  If the run queue is empty, return
   idle_thread. */
static struct thread *
next_thread_to_run (void) 
{
  if (list_empty (&ready_list))
    return idle_thread;
  else
    return list_entry (list_pop_front (&ready_list), struct thread, elem);
}

/* Completes a thread switch by activating the new thread's page
   tables, and, if the previous thread is dying, destroying it.

   At this function's invocation, we just switched from thread
   PREV, the new thread is already running, and interrupts are
   still disabled.  This function is normally invoked by
   thread_schedule() as its final action before returning, but
   the first time a thread is scheduled it is called by
   switch_entry() (see switch.S).

   It's not safe to call printf() until the thread switch is
   complete.  In practice that means that printf()s should be
   added at the end of the function.

   After this function and its caller returns, the thread switch
   is complete. */
void
thread_schedule_tail (struct thread *prev)
{
  struct thread *cur = running_thread ();
  
  ASSERT (intr_get_level () == INTR_OFF);

  /* Mark us as running. */
  cur->status = THREAD_RUNNING;
  cur->elem_list = NULL;


  /* Start new time slice. */
  thread_ticks = 0;

#ifdef USERPROG
  /* Activate the new address space. */
  process_activate ();
#endif

  /* If the thread we switched from is dying, destroy its struct
     thread.  This must happen late so that thread_exit() doesn't
     pull out the rug under itself.  (We don't free
     initial_thread because its memory was not obtained via
     palloc().) */
  if (prev != NULL && prev->status == THREAD_DYING && prev != initial_thread) 
    {
      ASSERT (prev != cur);
      palloc_free_page (prev);
    }
}

/* Schedules a new process.  At entry, interrupts must be off and
   the running process's state must have been changed from
   running to some other state.  This function finds another
   thread to run and switches to it.

   It's not safe to call printf() until thread_schedule_tail()
   has completed. */
static void
  schedule (void) 
{
  struct thread *cur = running_thread ();
  struct thread *next = next_thread_to_run ();
  struct thread *prev = NULL;
  ASSERT (intr_get_level () == INTR_OFF);
  ASSERT (cur->status != THREAD_RUNNING);
  ASSERT (is_thread (next));

  if (cur != next){
    prev = switch_threads (cur, next);
  }
  thread_schedule_tail (prev);

}

/* Returns a tid to use for a new thread. */
static tid_t
allocate_tid (void) 
{
  static tid_t next_tid = 1;
  tid_t tid;

  lock_acquire (&tid_lock);
  tid = next_tid++;
  lock_release (&tid_lock);

  return tid;
}

/* Offset of `stack' member within `struct thread'.
   Used by switch.S, which can't figure it out on its own. */
uint32_t thread_stack_ofs = offsetof (struct thread, stack);

/* Compares 2 threads based on descending order of priority. */
bool cmp_priority(const struct list_elem *a, const struct list_elem *b, void *aux UNUSED){
  struct thread *t_a = list_entry(a, struct thread, elem);
  struct thread *t_b = list_entry(b, struct thread, elem);
  return get_priority(t_a) > get_priority(t_b);
}

/* Adds a thread t to the ready list in sorted order. Yields the current thread
   if it no longer has the highest priority. */
static void add_to_ready_list(struct thread *t){
  list_insert_ordered (&ready_list, &t->elem, cmp_priority, NULL);
  t->elem_list = &ready_list;
}

static void print_ready_list (void){
  enum intr_level old_level;

  old_level = intr_disable();
  struct list_elem *e;
  PRINT ("Ready list: ");
  for (e = list_begin (&ready_list); e != list_end (&ready_list);
       e = list_next (e))
    {
      struct thread *t = list_entry (e, struct thread, elem);
      PRINT ("%s ", t->name);
    }
  PRINT ("\n");
  intr_set_level (old_level);

}


void yield_to_highest_thread(struct thread *t){
  if (get_priority(t) > get_priority(thread_current()) && !intr_context()){
    // printf("Yielding %s to %s\n", thread_current()->name, t->name);
    thread_yield();
  }
}

/* 
   Donates priority to lock holders in the Wait For Graph. Must be called 
   whenever priority of a thread changes. 
*/
void donate_priority (struct thread *donor){
  struct lock *wait_lock = donor->wait_for_lock;
  int max_donation_along_path = get_priority (donor); 
  while (wait_lock != NULL && wait_lock->holder != NULL) 
  {
    struct thread *t = wait_lock->holder;
    int highest_waiter_priority = 0;
    if (!list_empty (&wait_lock->semaphore.waiters)){
      struct thread *highest_waiter = list_entry (list_front (&wait_lock->semaphore.waiters), struct thread, elem);
      highest_waiter_priority = get_priority(highest_waiter);
    }
    int old_priority = get_priority (t);

    /* 
       Highest donated priority is the highest of all effective priorities along the path to t
       So its either highest waiter, or the propagated donation.
    */
    t->highest_donated_priority = MAX (max_donation_along_path, t->highest_donated_priority);
    t->highest_donated_priority = MAX (highest_waiter_priority, t->highest_donated_priority);
    max_donation_along_path = MAX (max_donation_along_path, get_priority (t));
    /*
      Resort the list that the thread is in
    */
    if (get_priority (t) != old_priority){
      sort_thread_in_list (t);
    }
    wait_lock = t->wait_for_lock;
  }
}

/* 
  Reinserts the thread if its inside of a list.
  Called whenever the thread's priority changes.
  The thread can either be in the semaphore waiting list, ready list, 
  or condition waiter list (*). 
*/
void sort_thread_in_list(struct thread *t){
   if (t->elem_list != NULL){
      PRINT ("Reinserting %s from list", t->name);
      list_remove(&t->elem);
      list_insert_ordered(t->elem_list, &t->elem, cmp_priority, NULL);
    }
}
