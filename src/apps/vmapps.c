// vmapps.c - programs that exercise virtual memory, plus the printing
// helpers that the shell's "vm" command uses.
#include "apps/apps.h"
#include "kernel/kernel.h"
#include "user/syscall.h"
#include "user/ulib.h"
#include "vm/vm.h"

void vm_print_page_table(uint32_t task_id) {
    uprintf("Page table of task %lu (allocated pages only):\n", task_id);
    uprintf("  VPN  VADDR   FLAGS  WHERE\n");
    uint32_t shown = 0;
    for (uint32_t vpn = 0; vpn < VM_PAGES; vpn++) {
        uint32_t pte = sys_vm_pte(task_id, vpn);
        if (!(pte & PTE_A)) {
            continue;
        }
        char f[6] = {
            (pte & PTE_P) ? 'P' : '-', (pte & PTE_R) ? 'R' : '-', (pte & PTE_D) ? 'D' : '-',
            (pte & PTE_W) ? 'W' : '-', (pte & PTE_S) ? 'S' : '-', '\0',
        };
        if (pte & PTE_P) {
            uprintf("  %3lu  0x%04lx  %s  frame %lu\n", vpn, vpn << PAGE_SHIFT, f, PTE_FRAME(pte));
        } else if (pte & PTE_S) {
            uprintf("  %3lu  0x%04lx  %s  swap slot %lu\n", vpn, vpn << PAGE_SHIFT, f, PTE_SLOT(pte));
        } else {
            uprintf("  %3lu  0x%04lx  %s  (not yet touched)\n", vpn, vpn << PAGE_SHIFT, f);
        }
        shown++;
    }
    if (!shown) {
        uprintf("  (no virtual memory allocated)\n");
    }
    uprintf("  flags: P=present R=referenced D=dirty W=writable S=has swap copy\n");
}

void vm_print_stats(void) {
    struct vm_stats s;
    sys_vm_stat(&s);
    uprintf("frames: %lu of %lu in use (%lu bytes each)\n", s.frames_used, s.frames_total,
            (uint32_t)PAGE_SIZE);
    uprintf("page faults: %lu  (zero-fill %lu, swap-in %lu)\n", s.faults, s.zero_fills, s.swap_ins);
    uprintf("evictions: %lu  (written to swap %lu)   segfaults: %lu\n", s.evictions, s.swap_outs,
            s.segfaults);
}

// Who owns each physical frame? Found by scanning every task's page table.
void vm_print_frames(void) {
    uint32_t free_frames = 0;
    for (uint32_t f = 0; f < NUM_FRAMES; f++) {
        uint32_t owner = 0xff, page = 0;
        for (uint32_t id = 0; id < MAX_TASKS && owner == 0xff; id++) {
            for (uint32_t vpn = 0; vpn < VM_PAGES; vpn++) {
                uint32_t pte = sys_vm_pte(id, vpn);
                if ((pte & PTE_P) && PTE_FRAME(pte) == f) {
                    owner = id;
                    page = vpn;
                    break;
                }
            }
        }
        if (owner == 0xff) {
            free_frames++;
        } else {
            uprintf("  frame %2lu: task %lu, page %lu\n", f, owner, page);
        }
    }
    uprintf("  (%lu frames free)\n", free_frames);
}

// vmdemo [pages]: allocate virtual pages, touch each one, read them back.
void app_vmdemo(void *arg) {
    uint32_t pages = arg ? (uint32_t)arg : 8;
    struct vm_stats s0, s1, s2;

    int base = sys_vm_alloc(pages * PAGE_SIZE, VM_WRITE);
    if (base < 0) {
        uprintf("[vmdemo] vm_alloc failed: %d\n", base);
        return;
    }
    uprintf("[vmdemo] allocated %lu pages at virtual 0x%04x (no frames used yet)\n", pages, base);

    sys_vm_stat(&s0);
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t v = 0xc0de0000u | i;
        int r = sys_vm_write((uint32_t)base + i * PAGE_SIZE + 100, &v, sizeof v);
        if (r < 0) {
            uprintf("[vmdemo] writing page %lu failed: %d%s\n", i, r,
                    r == E_NOMEM ? " (out of physical frames)" : "");
            return;
        }
    }
    sys_vm_stat(&s1);
    uprintf("[vmdemo] wrote one word per page: %lu page faults\n", s1.faults - s0.faults);

    uint32_t ok = 0;
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t v = 0;
        sys_vm_read((uint32_t)base + i * PAGE_SIZE + 100, &v, sizeof v);
        if (v == (0xc0de0000u | i)) {
            ok++;
        }
    }
    sys_vm_stat(&s2);
    uprintf("[vmdemo] read them back: %lu/%lu correct, %lu more page faults\n", ok, pages,
            s2.faults - s1.faults);
    vm_print_page_table((uint32_t)sys_self());
}

// vmsegv: read a virtual address that was never allocated.
void app_vmsegv(void *arg) {
    (void)arg;
    uint32_t v;
    uprintf("[vmsegv] reading virtual address 0x0000 (page 0 is never mapped)\n");
    sys_vm_read(0, &v, sizeof v);
    uprintf("[vmsegv] ...survived?! (should never print)\n");
}

// vmro: make a page read-only, then try to write it.
void app_vmro(void *arg) {
    (void)arg;
    int base = sys_vm_alloc(PAGE_SIZE, VM_WRITE);
    if (base < 0) {
        uprintf("[vmro] vm_alloc failed: %d\n", base);
        return;
    }
    sys_vm_write((uint32_t)base, "hello", 6);
    sys_vm_protect((uint32_t)base, PAGE_SIZE, VM_READ);
    char buf[6];
    sys_vm_read((uint32_t)base, buf, sizeof buf);
    uprintf("[vmro] page is now read-only; reading it works: \"%s\"\n", buf);
    uprintf("[vmro] now writing to it...\n");
    sys_vm_write((uint32_t)base, "oops", 5);
    uprintf("[vmro] ...survived?! (should never print)\n");
}
