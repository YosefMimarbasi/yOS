// swap.c - a "RAM disk" swap device.
//
// A real system would put swap on slow storage: an SD card, SPI flash, or
// external PSRAM. The Pico has none of those built in (its own flash is
// busy holding our code, and wears out after ~100k erases), so we set aside
// a separate area of SRAM and treat it strictly as a block device: pages go
// in and come out whole, through swap_read/swap_write, and nothing else ever
// touches it. Swapping the implementation of these four functions for an SD
// card driver would not change anything else in the VM system.
#include "lib/string.h"
#include "vm/swap.h"
#include "vm/vm.h"

static uint8_t swap_store[SWAP_SLOTS][PAGE_SIZE];
static uint8_t slot_used[SWAP_SLOTS];
static uint32_t used;

int swap_alloc(void) {
    for (uint32_t s = 0; s < SWAP_SLOTS; s++) {
        if (!slot_used[s]) {
            slot_used[s] = 1;
            used++;
            return (int)s;
        }
    }
    return -1;
}

void swap_free(uint32_t slot) {
    if (slot < SWAP_SLOTS && slot_used[slot]) {
        slot_used[slot] = 0;
        used--;
    }
}

void swap_read(uint32_t slot, uint8_t *page) {
    memcpy(page, swap_store[slot], PAGE_SIZE);
}

void swap_write(uint32_t slot, const uint8_t *page) {
    memcpy(swap_store[slot], page, PAGE_SIZE);
}

const void *swap_base(void) {
    return swap_store;
}

uint32_t swap_used(void) {
    return used;
}
