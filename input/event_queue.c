#include "input.h"

#define barrier() __asm__ volatile("" : : : "memory")

static struct input_event ring[EVQ_SIZE];
static volatile uint32_t head, tail;
static volatile uint64_t dropped;

bool evq_push(const struct input_event *e)
{
    uint32_t next = (head + 1) % EVQ_SIZE;
    if (next == tail) {
        dropped++;
        return false;
    }
    ring[head] = *e;
    barrier(); /* publish the slot before moving head */
    head = next;
    return true;
}

bool evq_pop(struct input_event *e)
{
    if (tail == head)
        return false;
    barrier();
    *e = ring[tail];
    barrier();
    tail = (tail + 1) % EVQ_SIZE;
    return true;
}

bool evq_empty(void) { return tail == head; }
uint64_t evq_dropped(void) { return dropped; }
