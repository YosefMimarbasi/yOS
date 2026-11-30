// vm.h - software-managed virtual memory.
#ifndef VM_VM_H
#define VM_VM_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/task.h"

// ---------------------------------------------------------------------------
// Geometry. Every task that uses virtual memory gets its own 64 KB virtual
// address space, divided into 64 pages of 1 KB. Physical memory for pages
// comes from a shared pool of only 16 frames (16 KB): far less than all the
// address spaces put together, which is the whole point.
// ---------------------------------------------------------------------------
#define PAGE_SHIFT   10u
#define PAGE_SIZE    (1u << PAGE_SHIFT)          // 1024 bytes
#define VM_PAGES     64u                         // pages per address space
#define VM_SIZE      (VM_PAGES * PAGE_SIZE)      // 64 KB
#define NUM_FRAMES   16u                         // physical page frames

// ---------------------------------------------------------------------------
// A page table entry (PTE): 32 bits describing one virtual page.
//
//   31  30  29  28  27  26        16 15        8 7          0
//  [ P | R | D | W | A | S | ...... |   slot    |   frame    ]
//
//   P  present     - the page is in a physical frame right now
//   R  referenced  - accessed since the replacement algorithm last looked
//   D  dirty       - written since it was loaded (must be saved before reuse)
//   W  writable    - writes are allowed (otherwise: protection fault)
//   A  allocated   - the page exists in this address space at all
//   S  swapped     - the page has a copy in swap slot `slot` (session 10)
// ---------------------------------------------------------------------------
#define PTE_P        (1u << 31)
#define PTE_R        (1u << 30)
#define PTE_D        (1u << 29)
#define PTE_W        (1u << 28)
#define PTE_A        (1u << 27)
#define PTE_S        (1u << 26)
#define PTE_FRAME(p) ((p) & 0xffu)
#define PTE_SLOT(p)  (((p) >> 8) & 0xffu)

// Flags for vm_alloc() / vm_protect()
#define VM_READ      0u
#define VM_WRITE     1u

struct vm_space {
    uint32_t pte[VM_PAGES];
    uint32_t brk;          // next unallocated virtual address
    uint32_t faults;       // page faults taken by this task
};

struct vm_stats {
    uint32_t frames_total;
    uint32_t frames_used;
    uint32_t faults;       // all page faults
    uint32_t zero_fills;   // faults satisfied with a fresh zeroed page
    uint32_t swap_ins;     // faults satisfied by reading swap
    uint32_t swap_outs;    // dirty pages written to swap on eviction
    uint32_t evictions;    // pages removed from a frame (clean or dirty)
    uint32_t segfaults;    // tasks killed for bad accesses
    uint32_t swap_used;    // swap slots holding a page
    uint32_t swap_total;
    uint32_t policy;       // VM_POLICY_*
};

// Page replacement policies (session 10)
#define VM_POLICY_FIFO   0u   // evict the page that was loaded longest ago
#define VM_POLICY_CLOCK  1u   // second chance: skip pages used recently

// vm_ctl() operations
#define VM_CTL_SET_POLICY  0u
#define VM_CTL_RESET_STATS 1u

void vm_init(void);
const void *vm_frames_base(void);      // for the shell's "mem" command
void vm_release(struct task *t);       // free everything a dying task used

// System call back-ends (kernel context). Addresses are virtual addresses
// in the calling task's space; buffers are ordinary user pointers.
uint32_t vm_alloc(uint32_t bytes, uint32_t flags);
uint32_t vm_protect(uint32_t vaddr, uint32_t len, uint32_t flags);
uint32_t vm_copy(uint32_t vaddr, uint8_t *buf, uint32_t len, bool to_vm);
uint32_t vm_pte(uint32_t task_id, uint32_t vpn);
void     vm_get_stats(struct vm_stats *out);
uint32_t vm_ctl(uint32_t op, uint32_t arg);

#endif
