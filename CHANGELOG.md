# Changelog

## 0.1.0 - early foundation (not yet booted)

Added
- Multiboot2 boot stub, 64-bit mode switch, higher-half kernel, linker script
- GDT with TSS (own stack for double faults), IDT, exception reporting, 8259
  PIC, PIT timer at 100 Hz, serial log, kernel panic screen, CPU identification,
  real-time clock, emulator power-off, keyboard-controller reset
- Multiboot2 parser, bitmap physical page allocator, first-fit heap with
  coalescing, 4-level page tables with read-only code and NX data
- PS/2 keyboard (scancode set 1, modifiers, caps lock, extended keys) and
  mouse (3 or 4 byte packets, scroll wheel), interrupt-driven, shared event queue
- Software graphics (fill, blend, rounded rectangles, gradients, circles,
  lines, anti-aliased 8x16 text), damage tracking, dark and light themes
- Window manager: move, resize, minimise, maximise, close, focus, z-order, Alt+Tab
- Desktop: wallpaper, movable icons, taskbar with clock, start menu with search
  and recent list, context menu, notifications, power dialogs
- Apps: Terminal, System Monitor, Calculator, Settings, About
- `build.sh`, `run.sh`, `test.sh`, `clean.sh`; host tests (405 checks) with
  sanitizers; kernel image checks; scripted QEMU test

Not yet verified
- Booting, ISO creation and everything that touches hardware (see
  `KNOWN_ISSUES.md`)
