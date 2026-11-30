// ringbuf.h - a fixed-size byte queue (circular buffer).
//
//      tail                 head
//       v                    v
//   [ . a b c d e . . . . . . ]      bytes a..e are waiting to be read
//
// The producer writes at head, the consumer reads at tail. With exactly one
// producer and one consumer (e.g. an interrupt handler and a task), each index
// is written by only one side, so no lock is needed: the producer only moves
// head, the consumer only moves tail.
//
// The indices are free-running 32-bit counters; we mask them with SIZE-1 to
// find the slot. SIZE must be a power of two. head - tail is the number of
// bytes stored, and works even after the counters wrap past 2^32.
#ifndef LIB_RINGBUF_H
#define LIB_RINGBUF_H

#include <stdbool.h>
#include <stdint.h>

#define RINGBUF_SIZE 256u

struct ringbuf {
    volatile uint32_t head;   // total bytes ever written
    volatile uint32_t tail;   // total bytes ever read
    uint8_t data[RINGBUF_SIZE];
};

static inline uint32_t ringbuf_count(const struct ringbuf *rb) {
    return rb->head - rb->tail;
}

static inline bool ringbuf_empty(const struct ringbuf *rb) {
    return rb->head == rb->tail;
}

static inline bool ringbuf_full(const struct ringbuf *rb) {
    return ringbuf_count(rb) == RINGBUF_SIZE;
}

// Returns false (and drops the byte) if the buffer is full.
static inline bool ringbuf_put(struct ringbuf *rb, uint8_t byte) {
    if (ringbuf_full(rb)) {
        return false;
    }
    rb->data[rb->head & (RINGBUF_SIZE - 1u)] = byte;
    rb->head = rb->head + 1u;   // publish only after the data is in place
    return true;
}

// Returns -1 if the buffer is empty.
static inline int ringbuf_get(struct ringbuf *rb) {
    if (ringbuf_empty(rb)) {
        return -1;
    }
    uint8_t byte = rb->data[rb->tail & (RINGBUF_SIZE - 1u)];
    rb->tail = rb->tail + 1u;
    return byte;
}

#endif
