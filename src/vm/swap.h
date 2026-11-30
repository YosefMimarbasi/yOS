// swap.h - the backing store that holds pages evicted from physical memory.
#ifndef VM_SWAP_H
#define VM_SWAP_H

#include <stdint.h>

#define SWAP_SLOTS 64u     // 64 slots of one page each

int      swap_alloc(void);                         // a free slot, or -1 if full
void     swap_free(uint32_t slot);
void     swap_read(uint32_t slot, uint8_t *page);  // slot -> frame
void     swap_write(uint32_t slot, const uint8_t *page);
uint32_t swap_used(void);
const void *swap_base(void);

#endif
