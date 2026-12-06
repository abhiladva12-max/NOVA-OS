/*
 * Device-independent input events. The PS/2 driver produces them today; a USB
 * HID driver can later push the same events into the same queue.
 */
#pragma once
#include "klib.h"

enum input_type { INPUT_KEY = 1, INPUT_MOUSE };

#define MOD_SHIFT 0x01
#define MOD_CTRL 0x02
#define MOD_ALT 0x04
#define MOD_SUPER 0x08
#define MOD_CAPS 0x10

#define MOUSE_LEFT 0x01
#define MOUSE_RIGHT 0x02
#define MOUSE_MIDDLE 0x04

/* Key codes are PS/2 set-1 make codes; bit 7 marks the extended (E0) keys. */
#define KEY_ESC 0x01
#define KEY_BACKSPACE 0x0E
#define KEY_TAB 0x0F
#define KEY_W 0x11
#define KEY_ENTER 0x1C
#define KEY_CAPSLOCK 0x3A
#define KEY_F4 0x3E
#define KEY_UP 0xC8
#define KEY_PGUP 0xC9
#define KEY_DOWN 0xD0
#define KEY_PGDN 0xD1
#define KEY_SUPER 0xDB

struct input_event {
    uint8_t type;
    /* keyboard */
    uint8_t key, mods;
    bool pressed, repeat;
    char ch; /* printable character, '\n', '\b', '\t', 27, or 0 */
    /* mouse: relative motion with +y downwards; wheel > 0 scrolls down */
    int16_t dx, dy;
    int8_t wheel;
    uint8_t buttons;
};

struct kbd_state {
    bool extended, caps;
    uint8_t skip;
    uint8_t down[32]; /* one bit per key code */
};

struct mouse_state {
    uint8_t packet[4];
    uint8_t have;
    bool wheel; /* 4-byte IntelliMouse packets */
};

/* Feed one raw byte; true when a complete event was written to *out. */
bool kbd_decode(struct kbd_state *s, uint8_t byte, struct input_event *out);
bool mouse_decode(struct mouse_state *s, uint8_t byte, struct input_event *out);

/* Single producer (IRQ) / single consumer (main loop) ring buffer. */
#define EVQ_SIZE 256
bool evq_push(const struct input_event *e);
bool evq_pop(struct input_event *e);
bool evq_empty(void);
uint64_t evq_dropped(void);
