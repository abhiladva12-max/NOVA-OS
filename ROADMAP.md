# Roadmap

State key: **Done** = implemented and host-tested; **Written** = compiled but
never booted; **Not started**.

| Phase | Goal | State |
|---|---|---|
| 1 | Repository and bootable kernel | Written (never booted) |
| 2 | CPU setup, exceptions, interrupts | Written (PIC only; APIC not started) |
| 3 | Physical and virtual memory | Written; allocators host-tested |
| 4 | Keyboard and mouse input | Written; decoders host-tested |
| 5 | Graphics engine and framebuffer | Done for software drawing; screen path never booted |
| 6 | Window manager and controls | Done (host-tested); never booted |
| 7 | Interactive desktop and taskbar | Done (host-tested); never booted; no login or lock screen |
| 8 | Processes and threads | Not started |
| 9 | RAM filesystem, persistent storage | Not started |
| 10 | File manager, filesystem terminal commands, persistent settings | Not started (Terminal and Settings exist without these) |
| 11 | More apps (editor, image viewer, archives) | Not started |
| 12 | Networking | Not started |
| 13 | Users and security | Not started |
| 14 | Installer and recovery | Not started |
| 15 | Stable release | Not started |

## Recommended next steps

1. **Boot it and fix what breaks.** Nothing else is worth building on an
   unbooted kernel.
2. Add a `usb-tablet` option or capture hints so the mouse works smoothly in
   QEMU.
3. Phase 8: kernel threads, a timer-driven scheduler, context switch.
4. Phase 9: block-device interface, RAM filesystem, then a simple on-disk
   filesystem and the Files app.
5. Then user mode and system calls, which is the point at which `sys.h` can
   become a real, enforced boundary.

## Migration to the original NOVA OS repository

Not started, and not allowed yet. The conditions you set (reproducible build,
boots in QEMU, working desktop and input, tested memory manager, tested
filesystem, documented recovery) are **not met**: no boot, no filesystem and
no recovery path exist. When they are, the plan is: back up `~/nova-os`,
import this repository's history into a new branch of it, rename the project
to NOVA OS, build and test there, and push nothing without your approval.
