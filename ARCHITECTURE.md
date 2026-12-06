# Architecture

## Design in one paragraph

GRUB loads one ELF file (`kernel.elf`) using the Multiboot2 protocol and
asks for a 1024x768x32 framebuffer. A small 32-bit assembly stub builds
temporary page tables and switches the CPU to 64-bit mode. The kernel runs in
the "higher half" of the address space. Everything (drivers, window manager,
desktop, apps) is linked into that one kernel image.

## Why GRUB and not Limine

The prompt allowed "Limine or another documented boot protocol". Multiboot2 is
documented, and GRUB comes from the standard Ubuntu package archive, so the
build needs no downloads. Limine would be a later option.

## Boot sequence

1. `boot/boot.asm` (32-bit): check that 64-bit mode exists, clear the
   page-table pages, map the first 4 GiB three ways (identity, direct map and
   kernel image) using 2 MiB pages, enable PAE, load CR3, set EFER.LME (and
   NXE when supported), enable paging and write protection, load a temporary
   GDT, and jump to 64-bit code.
2. 64-bit stub: set up segments, jump to the higher-half address, set the
   stack, and call `kmain(magic, info_address)`.
3. `kernel/main.c` initialises in this order: serial, log, GDT and TSS, IDT,
   Multiboot2 parser, CPU detection, memory map, physical allocator, final
   page tables, heap, self-tests, interrupt controller, timer, PS/2, screen
   buffers, desktop. Then it enables interrupts and enters the event loop.

## Address space

| Range | Contents |
|---|---|
| `0x0000...` (low half) | Unmapped after boot, so a NULL dereference faults |
| `0xFFFF800000000000` | Direct map of physical 0 to 4 GiB; writable, never executable |
| `0xFFFFFFFF80100000` | The kernel: code read-only and executable, constants read-only, data and bss writable and not executable |

## Layers

```
 applications/      Terminal, Monitor, Calculator, Settings, About
 desktop/           wallpaper, icons, taskbar, start menu, popups, theme
 window-manager/    windows, z-order, focus, drag/resize, hit testing
 compositor/        damage rectangles
 graphics/          pixels, shapes, text (portable, no hardware)
 include/sys.h      the only kernel interface apps use
 input/             scancode and mouse-packet decoders, event queue
 kernel/            boot info, memory, interrupts, drivers, panic
```

**Portable versus hardware code.** The Makefile splits sources into
`PORTABLE_C` and `HARDWARE_C`. Portable code never touches I/O ports, so the
same files compile into the kernel and into the Linux host tests. Hardware code
(`kernel/arch`, `kernel/drivers`, `vmm.c`, `main.c`) is only compiled for the
kernel and is what has not been tested.

## Interrupts and input

IRQs go through assembly stubs (`isr.asm`) that save registers and call
`isr_dispatch`. The PS/2 handler reads bytes and decodes them into
`struct input_event` (keyboard or mouse). Events go into a lock-free ring
buffer (one writer: the IRQ, one reader: the main loop). The main loop drains
the queue, runs the desktop, redraws damaged areas, and sleeps with
`sti; hlt` until the next interrupt. There is no polling loop.

`struct input_event` is device-independent. A future USB HID driver can push
the same events into the same queue.

## Graphics

Everything is drawn into a back buffer in system RAM. Anything that changes
registers a damage rectangle. `compositor/damage.c` merges overlapping
rectangles. For each rectangle, the desktop redraws wallpaper, icons, windows,
taskbar and popups, clipped to it, then copies only that rectangle to the
screen. Windows only ever draw inside their own clip rectangle.

The font is DejaVu Sans Mono rendered at 8x16 with anti-aliasing and committed as
`graphics/font_data.h` (`scripts/gen_font.py` regenerates it; licence in
`assets/fonts/`).

## Window manager

Up to 10 windows live in fixed slots; a separate order array is the z-order.
Pressing the mouse picks the target (button, edge, title bar or content) and
stores a drag. Moves and resizes update damage for the old and new
rectangle. Buttons act on release, so sliding away cancels them.

## The system interface

`include/sys.h` is the only header apps use to reach the kernel (uptime,
clock, memory statistics, allocation, reboot, shutdown). The host tests
provide a mock implementation, which proves that apps do not reach into
hardware. **It is a function-call boundary, not a security boundary**: there is no
user mode yet, so every app can read and write all kernel memory.

## Deliberate limits

PIC instead of APIC; one CPU; fixed 1024x768; no scheduler, so apps are
called from the main loop; no disk or filesystem; no networking. See
`ROADMAP.md`.
