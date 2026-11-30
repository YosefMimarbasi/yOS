// vm.c - Session 9: software-managed virtual memory with demand paging.
//
// The Cortex-M0+ has no MMU: the CPU cannot translate addresses by itself.
// So the kernel does it in software. A task never touches its virtual
// memory directly; it calls vm_read/vm_write (system calls), and the kernel
// translates each virtual address through the task's page table exactly as
// an MMU would, taking a "page fault" when the page is not in memory.
//
//   virtual address (16 bits used):  [ vpn: 6 bits | offset: 10 bits ]
//   physical address:                frame_mem[frame] + offset
//
// Pages are allocated lazily ("demand paging"): vm_alloc() only marks pages
// as existing. The first access to each one faults, and only then does the
// kernel find a free frame and fill it with zeros.
#include <stddef.h>

#include "kernel/errors.h"
#include "kernel/sched.h"
#include "lib/kprintf.h"
#include "lib/string.h"
#include "vm/vm.h"

static struct vm_space spaces[MAX_TASKS];                  // one per task slot

// The physical frames. Aligned to the page size, like real page frames.
static uint8_t frame_mem[NUM_FRAMES][PAGE_SIZE] __attribute__((aligned(PAGE_SIZE)));

// The "inverted page table": which virtual page lives in each frame. It
// lets us find a frame's owner without searching every page table.
struct frame {
    uint8_t used;
    uint8_t owner;         // task id
    uint8_t vpn;           // virtual page number within that task's space
};
static struct frame frames[NUM_FRAMES];

static struct vm_stats stats;

void vm_init(void) {
    stats.frames_total = NUM_FRAMES;
}

static struct vm_space *space_of(const struct task *t) {
    return &spaces[t->id];
}

// ---------------------------------------------------------------- frames

static int frame_alloc(void) {
    for (uint32_t f = 0; f < NUM_FRAMES; f++) {
        if (!frames[f].used) {
            return (int)f;
        }
    }
    return -1;             // physical memory is full (session 10 fixes this)
}

static void frame_free(uint32_t f) {
    frames[f].used = 0;
    stats.frames_used--;
}

// ---------------------------------------------------------------- faults

// The page is allocated but not present: give it a frame.
static uint32_t page_fault(struct task *t, uint32_t vpn) {
    struct vm_space *vs = space_of(t);
    int f = frame_alloc();
    if (f < 0) {
        return (uint32_t)E_NOMEM;
    }
    memset(frame_mem[f], 0, PAGE_SIZE);            // demand-zero
    stats.zero_fills++;

    frames[f].used = 1;
    frames[f].owner = t->id;
    frames[f].vpn = (uint8_t)vpn;
    stats.frames_used++;

    vs->pte[vpn] = (vs->pte[vpn] & ~0xffu) | PTE_P | (uint32_t)f;
    stats.faults++;
    vs->faults++;
    return 0;
}

// An access the program had no right to make. Like SIGSEGV on Linux, the
// offending task is killed.
static uint32_t segfault(struct task *t, uint32_t vaddr, const char *why) {
    kprintf("\n*** SEGMENTATION FAULT in task %u '%s': %s at virtual address 0x%04lx\n",
            t->id, t->name, why, vaddr);
    kprintf("Task killed; the rest of the system keeps running.\n");
    stats.segfaults++;
    sched_kill_current();
    return (uint32_t)E_FAULT;
}

// The software MMU: turn a virtual address into a pointer to the byte in
// physical memory, faulting the page in if needed. Returns NULL (and an
// error in *err) if the access is not allowed.
static uint8_t *translate(struct task *t, uint32_t vaddr, bool write, uint32_t *err) {
    struct vm_space *vs = space_of(t);
    uint32_t vpn = vaddr >> PAGE_SHIFT;

    if (vpn >= VM_PAGES || !(vs->pte[vpn] & PTE_A)) {
        *err = segfault(t, vaddr, "access to unmapped page");
        return NULL;
    }
    if (write && !(vs->pte[vpn] & PTE_W)) {
        *err = segfault(t, vaddr, "write to read-only page");
        return NULL;
    }
    if (!(vs->pte[vpn] & PTE_P)) {
        *err = page_fault(t, vpn);
        if (*err) {
            return NULL;
        }
    }
    // What an MMU does in hardware on every access: note that the page was
    // used (for the replacement algorithm) and, for writes, modified.
    vs->pte[vpn] |= PTE_R | (write ? PTE_D : 0);
    return frame_mem[PTE_FRAME(vs->pte[vpn])] + (vaddr & (PAGE_SIZE - 1));
}

// ---------------------------------------------------------------- system calls

uint32_t vm_alloc(uint32_t bytes, uint32_t flags) {
    struct vm_space *vs = space_of(current_task);
    if (vs->brk == 0) {
        vs->brk = PAGE_SIZE;   // never hand out page 0: a NULL pointer must fault
    }
    uint32_t pages = (bytes + PAGE_SIZE - 1) >> PAGE_SHIFT;
    if (pages == 0 || pages > (VM_SIZE - vs->brk) >> PAGE_SHIFT) {
        return (uint32_t)E_NOMEM;
    }
    uint32_t base = vs->brk;
    for (uint32_t i = 0; i < pages; i++) {
        vs->pte[(base >> PAGE_SHIFT) + i] = PTE_A | ((flags & VM_WRITE) ? PTE_W : 0);
    }
    vs->brk += pages * PAGE_SIZE;
    return base;   // no frames used yet: they arrive one fault at a time
}

uint32_t vm_protect(uint32_t vaddr, uint32_t len, uint32_t flags) {
    struct vm_space *vs = space_of(current_task);
    uint32_t first = vaddr >> PAGE_SHIFT;
    uint32_t last = (vaddr + len - 1) >> PAGE_SHIFT;
    if (len == 0 || last >= VM_PAGES) {
        return (uint32_t)E_INVAL;
    }
    for (uint32_t vpn = first; vpn <= last; vpn++) {
        if (!(vs->pte[vpn] & PTE_A)) {
            return (uint32_t)E_INVAL;
        }
    }
    for (uint32_t vpn = first; vpn <= last; vpn++) {
        if (flags & VM_WRITE) {
            vs->pte[vpn] |= PTE_W;
        } else {
            vs->pte[vpn] &= ~PTE_W;
        }
    }
    return 0;
}

// Copy between a user buffer and virtual memory, one page at a time (each
// page may live in a different frame, or need to be faulted in).
uint32_t vm_copy(uint32_t vaddr, uint8_t *buf, uint32_t len, bool to_vm) {
    uint32_t done = 0;
    while (len > 0) {
        uint32_t chunk = PAGE_SIZE - (vaddr & (PAGE_SIZE - 1));
        if (chunk > len) {
            chunk = len;
        }
        uint32_t err;
        uint8_t *p = translate(current_task, vaddr, to_vm, &err);
        if (!p) {
            return err;
        }
        if (to_vm) {
            memcpy(p, buf, chunk);
        } else {
            memcpy(buf, p, chunk);
        }
        vaddr += chunk;
        buf += chunk;
        len -= chunk;
        done += chunk;
    }
    return done;
}

uint32_t vm_pte(uint32_t task_id, uint32_t vpn) {
    if (task_id >= MAX_TASKS || vpn >= VM_PAGES) {
        return 0;
    }
    return spaces[task_id].pte[vpn];
}

void vm_get_stats(struct vm_stats *out) {
    *out = stats;
}

void vm_release(struct task *t) {
    struct vm_space *vs = space_of(t);
    for (uint32_t f = 0; f < NUM_FRAMES; f++) {
        if (frames[f].used && frames[f].owner == t->id) {
            frame_free(f);
        }
    }
    memset(vs, 0, sizeof *vs);
}
