/* Legacy 8259 PIC. APIC support is not implemented yet. */
#include "arch.h"

#define PIC1 0x20
#define PIC2 0xA0

void pic_init(void)
{
    outb(PIC1, 0x11);
    io_wait();
    outb(PIC2, 0x11);
    io_wait();
    outb(PIC1 + 1, 0x20); /* IRQ 0..7  -> vectors 32..39 */
    io_wait();
    outb(PIC2 + 1, 0x28); /* IRQ 8..15 -> vectors 40..47 */
    io_wait();
    outb(PIC1 + 1, 0x04);
    io_wait();
    outb(PIC2 + 1, 0x02);
    io_wait();
    outb(PIC1 + 1, 0x01);
    io_wait();
    outb(PIC2 + 1, 0x01);
    io_wait();
    outb(PIC1 + 1, 0xFF); /* mask everything until a driver asks */
    outb(PIC2 + 1, 0xFF);
}

void pic_unmask(int irq)
{
    uint16_t port = irq < 8 ? PIC1 + 1 : PIC2 + 1;
    outb(port, inb(port) & ~(1u << (irq & 7)));
    if (irq >= 8)
        outb(PIC1 + 1, inb(PIC1 + 1) & ~(1u << 2)); /* cascade */
}

void pic_eoi(int irq)
{
    if (irq >= 8)
        outb(PIC2, 0x20);
    outb(PIC1, 0x20);
}

bool pic_is_spurious(int irq)
{
    if (irq != 7 && irq != 15)
        return false;
    uint16_t port = irq == 7 ? PIC1 : PIC2;
    outb(port, 0x0B); /* read in-service register */
    if (inb(port) & 0x80)
        return false;
    if (irq == 15)
        outb(PIC1, 0x20); /* the master still needs an EOI */
    return true;
}
