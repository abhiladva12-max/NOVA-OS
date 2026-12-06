/* 8042 controller: keyboard on IRQ1, mouse on IRQ12. Interrupt driven. */
#include "arch.h"
#include "input.h"

#define PS2_DATA 0x60
#define PS2_STATUS 0x64
#define PS2_COMMAND 0x64

static struct kbd_state keyboard;
static struct mouse_state mouse;
static volatile uint64_t key_events, mouse_events;

/* The waits below are bounded and only used during initialisation. */
static void wait_write(void)
{
    for (int i = 0; i < 100000 && (inb(PS2_STATUS) & 0x02); i++)
        io_wait();
}

static int read_data(void)
{
    for (int i = 0; i < 200000; i++) {
        if (inb(PS2_STATUS) & 0x01)
            return inb(PS2_DATA);
        io_wait();
    }
    return -1;
}

static void command(uint8_t c)
{
    wait_write();
    outb(PS2_COMMAND, c);
}

static void write_data(uint8_t d)
{
    wait_write();
    outb(PS2_DATA, d);
}

/* Send a byte to the keyboard or mouse and wait for its ACK. */
static bool device_command(bool to_mouse, uint8_t byte)
{
    for (int attempt = 0; attempt < 3; attempt++) {
        if (to_mouse)
            command(0xD4);
        write_data(byte);
        int reply = read_data();
        if (reply == 0xFA)
            return true;
        if (reply != 0xFE) /* 0xFE = resend */
            break;
    }
    return false;
}

void ps2_flush(void)
{
    for (int i = 0; i < 64 && (inb(PS2_STATUS) & 0x01); i++) {
        inb(PS2_DATA);
        io_wait();
    }
}

/* Shared by both IRQs: status bit 5 says which device sent the byte. */
static void ps2_irq(void)
{
    for (int i = 0; i < 16; i++) {
        uint8_t status = inb(PS2_STATUS);
        if (!(status & 0x01))
            return;
        uint8_t byte = inb(PS2_DATA);
        struct input_event e;
        if (status & 0x20) {
            if (mouse_decode(&mouse, byte, &e)) {
                mouse_events++;
                evq_push(&e);
            }
        } else if (kbd_decode(&keyboard, byte, &e)) {
            key_events++;
            evq_push(&e);
        }
    }
}

void ps2_init(void)
{
    command(0xAD); /* disable both ports while configuring */
    command(0xA7);
    ps2_flush();

    command(0x20);
    int config = read_data();
    if (config < 0) {
        klog("[ps2] controller not responding; no keyboard or mouse");
        return;
    }
    config &= ~0x03; /* IRQs off during setup */
    config |= 0x40;  /* translate to scancode set 1 */
    command(0x60);
    write_data((uint8_t)config);

    command(0xAE);
    bool keyboard_ok = device_command(false, 0xF4); /* enable scanning */
    command(0xAD); /* hold the keyboard back while the mouse is set up */

    command(0xA8);
    bool mouse_ok = device_command(true, 0xF6); /* defaults */
    if (mouse_ok) {
        /* sample rates 200,100,80 switch on the scroll wheel */
        static const uint8_t knock[] = {200, 100, 80};
        for (int i = 0; i < 3; i++) {
            device_command(true, 0xF3);
            device_command(true, knock[i]);
        }
        if (device_command(true, 0xF2))
            mouse.wheel = read_data() == 3;
        mouse_ok = device_command(true, 0xF4); /* start reporting */
    }
    command(0xAE);

    config &= ~0x30; /* both clocks on */
    config |= 0x01 | (mouse_ok ? 0x02 : 0);
    command(0x60);
    write_data((uint8_t)config);

    irq_register(1, ps2_irq);
    irq_register(12, ps2_irq);
    klog("[ps2] keyboard %s, mouse %s, wheel %s",
         keyboard_ok ? "ok" : "no ACK", mouse_ok ? "ok" : "missing",
         mouse.wheel ? "yes" : "no");
}

void ps2_stats(uint64_t *keys, uint64_t *mice)
{
    *keys = key_events;
    *mice = mouse_events;
}
