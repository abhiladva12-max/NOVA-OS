# Known issues and limits

## Must be checked first

1. **The kernel has never been booted.** All hardware-facing code is
   untested: the 32-bit start-up, paging switch, GDT/IDT/TSS loading, PIC, PIT,
   PS/2 controller setup, framebuffer output, RTC, power-off and reset. The
   boot stub was verified by disassembling the linked binary and checking
   addresses, bits and jumps, which is not the same as running it.
2. **No ISO has been created.** The build recipe is in the Makefile and
   `build.sh`, but the tools were not available where the code was written.
3. **The QEMU test script has never run against QEMU.** Its coordinates are
   consistent with the desktop code, but QEMU's real input injection and
   shutdown behaviour are unverified. Power-off writes to the emulator ports
   `0x604`, `0xB004` and `0x4004`. If none works, the screen shows a "power off
   is not supported" message and the QEMU test fails at its last step.

## Design limits

- No user mode, processes, scheduler or system calls. Every app runs inside
  the kernel, shares all memory, and a bug in an app can crash the system.
  `sys.h` is not a security boundary. **Nothing here is secure**; there are
  no accounts, passwords, permissions or isolation.
- No filesystem or disk driver. Settings are lost at power-off. The Terminal
  has no file commands. The Files, editor, image viewer and archive apps do
  not exist.
- 8259 PIC only; no APIC; one CPU. Needs a PC with legacy PS/2 emulation (QEMU
  has it; some modern real machines only emulate it for USB keyboards).
- No USB HID. The mouse is relative PS/2, so QEMU must capture the pointer.
- Display is whatever GRUB sets (requested 1024x768x32). Settings cannot
  change resolution. 24-bit and BGR framebuffers are handled but untested.
  The panic screen only supports 32-bit.
- The framebuffer is mapped write-back instead of write-combining. That is
  fine in QEMU, but could be slow on real hardware.
- Shutdown only works in emulators; there is no ACPI. Restart uses the keyboard
  controller reset line.

## Smaller limits

- US keyboard layout only; no layout switching, LEDs or Pause/PrintScreen.
  The keypad behaves as if Num Lock is on. Key repeat comes from the keyboard
  hardware's own typematic rate.
- Wheel direction and the 4th mouse byte follow the IntelliMouse protocol but
  were not checked against hardware.
- ASCII text only (no Unicode). Fixed 8x16 font.
- At most 10 windows; the scrollback of the Terminal is 200 lines.
- Heap is first-fit (slow when fragmented) and not interrupt-safe. The physical
  allocator manages at most 4 GiB and needs one contiguous run for the
  heap and back buffers.
- "Pinned applications" in the start menu is just the list of all apps. There
  is no network or sound indicator, no lock or login screen, and no
  animations. The tray only shows the clock.
- Icons are drawn from code, not loaded from image files.
- The calculator is integer only (64-bit with overflow checks).
