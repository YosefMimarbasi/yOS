// list.h - intrusive circular doubly-linked lists (the Linux kernel's trick).
//
// "Intrusive" means the links live *inside* the objects being listed:
//
//     struct task { ...; struct list_node node; ... };
//
// so putting a task on a list never allocates memory, and removing it is
// O(1) given only the task. A list is a "head" node whose next/prev point at
// the first/last element; an empty list's head points at itself:
//
//     head <-> A <-> B <-> C <-> (back to head)
//
// container_of() turns a pointer to the embedded node back into a pointer
// to the structure that contains it.
#ifndef LIB_LIST_H
#define LIB_LIST_H

#include <stdbool.h>
#include <stddef.h>

struct list_node {
    struct list_node *next;
    struct list_node *prev;
};

#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

static inline void list_init(struct list_node *head) {
    head->next = head;
    head->prev = head;
}

static inline bool list_empty(const struct list_node *head) {
    return head->next == head;
}

// Insert n between a and b (which must be adjacent).
static inline void list_insert_between(struct list_node *n, struct list_node *a,
                                       struct list_node *b) {
    n->prev = a;
    n->next = b;
    a->next = n;
    b->prev = n;
}

static inline void list_push_back(struct list_node *head, struct list_node *n) {
    list_insert_between(n, head->prev, head);
}

// Insert n immediately before the existing element pos.
static inline void list_insert_before(struct list_node *pos, struct list_node *n) {
    list_insert_between(n, pos->prev, pos);
}

static inline void list_remove(struct list_node *n) {
    n->prev->next = n->next;
    n->next->prev = n->prev;
    n->next = n->prev = n;   // a removed node is a list of one: safe to remove again
}

// Remove and return the first element, or NULL if the list is empty.
static inline struct list_node *list_pop_front(struct list_node *head) {
    if (list_empty(head)) {
        return NULL;
    }
    struct list_node *n = head->next;
    list_remove(n);
    return n;
}

#define list_for_each(pos, head) \
    for ((pos) = (head)->next; (pos) != (head); (pos) = (pos)->next)

#endif
