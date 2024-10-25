#include "devices/timer.h"
#include <debug.h>
#include <inttypes.h>
#include <round.h>
#include <stdio.h>
#include "devices/pit.h"
#include "threads/interrupt.h"
#include "threads/synch.h"
#include "threads/thread.h"
#include "lib/fixed-point.h"
#include "utils.h"
#define DEBUG

  
/* See [8254] for hardware details of the 8254 timer chip. */

#if TIMER_FREQ < 19
#error 8254 timer requires TIMER_FREQ >= 19
#endif
#if TIMER_FREQ > 1000
#error TIMER_FREQ <= 1000 recommended
#endif

/* List of threads that are sleeping. The threads are added to this list by 
  timer_sleep() */
static struct list sleeping_list; 
/* Semaphore to gain exclusive access to the sleeping list*/
static struct semaphore sema_sleeping_list;

/* Number of timer ticks since OS booted. */
static int64_t ticks;

/* Number of loops per timer tick.
   Initialized by timer_calibrate(). */
static unsigned loops_per_tick;

extern struct thread *idle_thread;

static intr_handler_func timer_interrupt;
static bool too_many_loops (unsigned loops);
static void busy_wait (int64_t loops);
static void real_time_sleep (int64_t num, int32_t denom);
static void real_time_delay (int64_t num, int32_t denom);


static void 
init_sleeping_thread (struct thread* t, int64_t wake_up_time){
    ASSERT (t != NULL);
    t->wake_up_time = wake_up_time;
}
static bool 
less_sleeping(const struct list_elem *a,
                   const struct list_elem *b,
                   void *aux UNUSED){
  struct thread *t_a = list_entry(a, struct thread, sleep_elem);
  struct thread *t_b = list_entry(b, struct thread, sleep_elem);
  return t_a->wake_up_time < t_b->wake_up_time;
}

/* Sets up the timer to interrupt TIMER_FREQ times per second,
   and registers the corresponding interrupt. */
void
timer_init (void) 
{
  pit_configure_channel (0, 2, TIMER_FREQ);
  intr_register_ext (0x20, timer_interrupt, "8254 Timer");
  list_init(&sleeping_list);
  sema_init(&sema_sleeping_list, 1); 
}

/* Calibrates loops_per_tick, used to implement brief delays. */
void
timer_calibrate (void) 
{
  unsigned high_bit, test_bit;

  ASSERT (intr_get_level () == INTR_ON);
  printf ("Calibrating timer...  ");

  /* Approximate loops_per_tick as the largest power-of-two
     still less than one timer tick. */
  loops_per_tick = 1u << 10;
  while (!too_many_loops (loops_per_tick << 1)) 
    {
      loops_per_tick <<= 1;
      ASSERT (loops_per_tick != 0);
    }

  /* Refine the next 8 bits of loops_per_tick. */
  high_bit = loops_per_tick;
  for (test_bit = high_bit >> 1; test_bit != high_bit >> 10; test_bit >>= 1)
    if (!too_many_loops (high_bit | test_bit))
      loops_per_tick |= test_bit;

  printf ("%'"PRIu64" loops/s.\n", (uint64_t) loops_per_tick * TIMER_FREQ);
}

/* Returns the number of timer ticks since the OS booted. */
int64_t
timer_ticks (void) 
{
  enum intr_level old_level = intr_disable ();
  int64_t t = ticks;
  intr_set_level (old_level);
  return t;
}


/* Returns the number of timer ticks elapsed since THEN, which
   should be a value once returned by timer_ticks(). */
int64_t
timer_elapsed (int64_t then) 
{
  return timer_ticks () - then;
}

/* Sleeps for approximately TICKS timer ticks.  Interrupts must
   be turned on. */
void
timer_sleep (int64_t ticks) 
{
  if (ticks <= 0)
    return;

  int64_t start = timer_ticks ();

  struct thread *t = thread_current();
  ASSERT (intr_get_level () == INTR_ON);
  init_sleeping_thread(t, start + ticks);

  // Needs mutual exclusion to ensure the lists are inserted in correct order
  // Other threads may add onto the list, which changes the order of the list. 
  sema_down(&sema_sleeping_list);
  list_insert_ordered(&sleeping_list, &t->sleep_elem, less_sleeping, NULL);
  sema_up(&sema_sleeping_list);

  // Initialise sema to 0, and wait for the thread to be waken up 
  // by timer_interrupt
  // timer_interrupt will call sema_up to wake the thread up
  sema_down(&t->timer_sema);

}

/* Sleeps for approximately MS milliseconds.  Interrupts must be
   turned on. */
void
timer_msleep (int64_t ms) 
{
  real_time_sleep (ms, 1000);
}

/* Sleeps for approximately US microseconds.  Interrupts must be
   turned on. */
void
timer_usleep (int64_t us) 
{
  real_time_sleep (us, 1000 * 1000);
}

/* Sleeps for approximately NS nanoseconds.  Interrupts must be
   turned on. */
void
timer_nsleep (int64_t ns) 
{
  real_time_sleep (ns, 1000 * 1000 * 1000);
}

/* Busy-waits for approximately MS milliseconds.  Interrupts need
   not be turned on.

   Busy waiting wastes CPU cycles, and busy waiting with
   interrupts off for the interval between timer ticks or longer
   will cause timer ticks to be lost.  Thus, use timer_msleep()
   instead if interrupts are enabled. */
void
timer_mdelay (int64_t ms) 
{
  real_time_delay (ms, 1000);
}

/* Sleeps for approximately US microseconds.  Interrupts need not
   be turned on.

   Busy waiting wastes CPU cycles, and busy waiting with
   interrupts off for the interval between timer ticks or longer
   will cause timer ticks to be lost.  Thus, use timer_usleep()
   instead if interrupts are enabled. */
void
timer_udelay (int64_t us) 
{
  real_time_delay (us, 1000 * 1000);
}

/* Sleeps execution for approximately NS nanoseconds.  Interrupts
   need not be turned on.

   Busy waiting wastes CPU cycles, and busy waiting with
   interrupts off for the interval between timer ticks or longer
   will cause timer ticks to be lost.  Thus, use timer_nsleep()
   instead if interrupts are enabled.*/
void
timer_ndelay (int64_t ns) 
{
  real_time_delay (ns, 1000 * 1000 * 1000);
}

/* Prints timer statistics. */
void
timer_print_stats (void) 
{
  printf ("Timer: %"PRId64" ticks\n", timer_ticks ());
}

static void calc_recent_cpu(struct thread *t, void *aux UNUSED){
  fixed_point_t first_part = fp_mul_int(load_avg, 2);
  fixed_point_t second_part = fp_div(first_part, fp_add_int(first_part, 1));
  fixed_point_t result = fp_add_int(fp_mul(second_part, t->recent_cpu), t->nice);
  // printf("first part: %i", first_part);
  // printf("second part: %i", second_part);
	t->recent_cpu = result;
}

/* Timer interrupt handler. */

static void
timer_interrupt (struct intr_frame *args UNUSED)
{
  // printf("Current thread: %s, cpu: %i", thread_current()->name, thread_current()->recent_cpu);
  thread_tick ();

  enum intr_level old_level = intr_disable();

  ticks ++;
  if (thread_mlfqs){

    if (thread_current() != idle_thread) {
      thread_current()->recent_cpu = fp_add_int(thread_current()->recent_cpu, 1);
    }

    if (timer_ticks() % TIMER_FREQ == 0){

      calculate_load_avg ();
      thread_foreach(&calc_recent_cpu, NULL);

    }

    if (timer_ticks() % TIME_SLICE == 0) {
      thread_foreach(&thread_update_priority, NULL);
      list_sort (&ready_list, cmp_priority, NULL); // Sort all threads after updating priorities

      if (!list_empty(&ready_list)) { 
        struct thread *t_front = list_entry(list_front(&ready_list), struct thread, elem);
      /* 
      If there is another thread with the same highest priority, 
      we yield it to implement round robin scheduling. 
      */
        if (get_priority(t_front) == get_priority(thread_current())){
          if (!intr_context()){
            thread_yield ();
          } else {
            intr_yield_on_return ();
          }
        }
      }
    
    }
    yield_to_highest_thread ();
  
  }


  struct list_elem *e;

  while (!list_empty(&sleeping_list)){
    e = list_front(&sleeping_list);
    struct thread *t = list_entry (e, struct thread, sleep_elem);
    if (t->wake_up_time <= timer_ticks()){
      sema_up(&t->timer_sema); // Unblocks the thread
      list_pop_front(&sleeping_list);
    } else{
      break;
    }
  }
  intr_set_level(old_level);


}

/* Returns true if LOOPS iterations waits for more than one timer
   tick, otherwise false. */
static bool
too_many_loops (unsigned loops) 
{
  /* Wait for a timer tick. */
  int64_t start = ticks;
  while (ticks == start)
    barrier ();

  /* Run LOOPS loops. */
  start = ticks;
  busy_wait (loops);

  /* If the tick count changed, we iterated too long. */
  barrier ();
  return start != ticks;
}

/* Iterates through a simple loop LOOPS times, for implementing
   brief delays.

   Marked NO_INLINE because code alignment can significantly
   affect timings, so that if this function was inlined
   differently in different places the results would be difficult
   to predict. */
static void NO_INLINE
busy_wait (int64_t loops) 
{
  while (loops-- > 0)
    barrier ();
}

/* Sleep for approximately NUM/DENOM seconds. */
static void
real_time_sleep (int64_t num, int32_t denom) 
{
  /* Convert NUM/DENOM seconds into timer ticks, rounding down.
          
        (NUM / DENOM) s          
     ---------------------- = NUM * TIMER_FREQ / DENOM ticks. 
     1 s / TIMER_FREQ ticks
  */
  int64_t ticks = num * TIMER_FREQ / denom;

  ASSERT (intr_get_level () == INTR_ON);
  if (ticks > 0)
    {
      /* We're waiting for at least one full timer tick.  Use
         timer_sleep() because it will yield the CPU to other
         processes. */                
      timer_sleep (ticks); 
    }
  else 
    {
      /* Otherwise, use a busy-wait loop for more accurate
         sub-tick timing. */
      real_time_delay (num, denom); 
    }
}

/* Busy-wait for approximately NUM/DENOM seconds. */
static void
real_time_delay (int64_t num, int32_t denom)
{
  /* Scale the numerator and denominator down by 1000 to avoid
     the possibility of overflow. */
  ASSERT (denom % 1000 == 0);
  busy_wait (loops_per_tick * num / 1000 * TIMER_FREQ / (denom / 1000)); 
}

