/* Programmable interval timer on IRQ0. */
#include "arch.h"

static volatile uint64_t ticks;
static uint32_t tick_hz = 100;

static void pit_irq(void)
{
    ticks++;
}

void pit_init(uint32_t hz)
{
    uint32_t divisor = 1193182 / hz;
    tick_hz = hz;
    outb(0x43, 0x36); /* channel 0, lo/hi, square wave */
    outb(0x40, divisor & 0xFF);
    outb(0x40, divisor >> 8);
    irq_register(0, pit_irq);
}

uint64_t pit_uptime_ms(void)
{
    return ticks * 1000 / tick_hz;
}
