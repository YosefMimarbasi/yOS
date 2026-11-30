// inversion.c - priority inversion, and how priority inheritance fixes it.
//
// Three tasks share one mutex:
//   H (prio 2) needs the mutex briefly
//   M (prio 5) has nothing to do with the mutex, but computes for 100 ms
//   L (prio 6) holds the mutex for 50 ms of work
//
// Timeline (ms):   0     10     20                  120      150
//   inheritance OFF:  L locks  H blocks  M preempts L ... M done, L resumes, L unlocks -> H waited 140
//   inheritance ON:   L locks  H blocks, L boosted to 2; M can't preempt; L unlocks at 50 -> H waited 40
#include "apps/apps.h"
#include "user/syscall.h"
#include "user/ulib.h"

// Ids shared by the demo tasks. They are globals used by several user
// tasks, so they must live in the shared user data area.
static int go_low USER_DATA, go_mid USER_DATA, go_high USER_DATA, done USER_DATA;
static int demo_mutex USER_DATA;
static int demo_inherit USER_DATA;

// Spin until we have used `ms` milliseconds of CPU time. Time spent
// preempted does not count, so this models real computation.
static void work_ms(uint32_t ms) {
    uint32_t start = sys_cpu_time();
    while (sys_cpu_time() - start < ms) {
    }
}

static void low_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_low, WAIT_FOREVER);
        sys_mutex_lock((uint32_t)demo_mutex);
        work_ms(50);                         // critical section
        sys_mutex_unlock((uint32_t)demo_mutex);
        sys_sem_post((uint32_t)done);
    }
}

static void mid_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_mid, WAIT_FOREVER);
        work_ms(100);                        // unrelated CPU-heavy work
        sys_sem_post((uint32_t)done);
    }
}

static void high_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_high, WAIT_FOREVER);
        uint32_t t0 = sys_ticks();
        sys_mutex_lock((uint32_t)demo_mutex);
        uint32_t waited = sys_ticks() - t0;
        sys_mutex_unlock((uint32_t)demo_mutex);
        uprintf("[inversion] inheritance %s: H waited %lu ms for the mutex\n",
                demo_inherit ? "ON " : "OFF", waited);
        sys_sem_post((uint32_t)done);
    }
}

void inversion_demo(void) {
    go_low = sys_sem_create(0);
    go_mid = sys_sem_create(0);
    go_high = sys_sem_create(0);
    done = sys_sem_create(0);
    int h = sys_spawn("inv-H", high_task, 0, 2);
    int m = sys_spawn("inv-M", mid_task, 0, 5);
    int l = sys_spawn("inv-L", low_task, 0, 6);
    if (go_low < 0 || go_mid < 0 || go_high < 0 || done < 0 || h < 0 || m < 0 || l < 0) {
        uprintf("inversion: out of semaphores or task slots\n");
    } else {
        for (demo_inherit = 0; demo_inherit <= 1; demo_inherit++) {
            demo_mutex = sys_mutex_create(demo_inherit);
            sys_sem_post((uint32_t)go_low);    // L grabs the mutex...
            sys_sleep(10);
            sys_sem_post((uint32_t)go_high);   // ...H blocks on it...
            sys_sleep(10);
            sys_sem_post((uint32_t)go_mid);    // ...and M arrives.
            for (int i = 0; i < 3; i++) {
                sys_sem_wait((uint32_t)done, WAIT_FOREVER);
            }
            sys_mutex_destroy((uint32_t)demo_mutex);
        }
    }
    // Clean up: kill the helpers (each is blocked on its semaphore), then
    // free the semaphores.
    if (h >= 0) sys_kill((uint32_t)h);
    if (m >= 0) sys_kill((uint32_t)m);
    if (l >= 0) sys_kill((uint32_t)l);
    sys_sem_destroy((uint32_t)go_low);
    sys_sem_destroy((uint32_t)go_mid);
    sys_sem_destroy((uint32_t)go_high);
    sys_sem_destroy((uint32_t)done);
}
