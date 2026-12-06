# NEW DESKTOP OS (future name: NOVA OS)

A from-scratch 64-bit (x86-64) desktop operating system written in C and
assembly. It has its own kernel, memory manager, PS/2 keyboard and mouse
drivers, graphics code, window manager, desktop and five small applications.

This is an **early foundation (version 0.1.0)**, not a finished Windows
replacement. Read "Honest status" before anything else.

## Honest status

| State | Meaning |
|---|---|
| Compiled | Builds with no compiler warnings |
| Host-tested | The logic runs on Linux under AddressSanitizer and UBSan and passes automated checks. It has **not** run on the OS itself |
| Boot-tested | Verified inside QEMU |

**Nothing is boot-tested yet.** The code was written in an environment without
QEMU or the ISO tools, so the kernel has never been started and no ISO has
been created. Your first `./build.sh` and `./run.sh` is the first real boot,
and bugs that only appear at boot are likely. See `KNOWN_ISSUES.md`.

| Feature | State |
|---|---|
| Multiboot2 entry, switch to 64-bit mode, higher-half kernel | Compiled; machine code read and checked by hand; not boot-tested |
| GDT, TSS, IDT, CPU exceptions, 8259 PIC, PIT timer, serial log, panic screen | Compiled; not boot-tested |
| Physical page allocator, kernel heap | Compiled; host-tested; boot self-test written but never run |
| Paging with 4-level tables, read-only code, NX data | Compiled; not boot-tested |
| PS/2 keyboard and mouse (interrupt driven, event queue) | Decoders host-tested; controller setup compiled only |
| Graphics, damage tracking, theme, dark/light | Host-tested (rendered screenshots) |
| Window manager (move, resize, minimise, maximise, close, focus, Alt+Tab) | Host-tested with real mouse packets |
| Desktop: icons, taskbar, start menu with search, context menu, dialogs, clock | Host-tested |
| Apps: Terminal, System Monitor, Calculator, Settings, About | Host-tested; they run inside the kernel |
| APIC, filesystem, disks, processes, user mode, system calls, networking, accounts, security, USB, installer | **Not implemented** |
| Files app, text editor, image viewer, archive manager, login and lock screens | **Not implemented** |

## Quick start (Ubuntu, including WSL2)

```
sudo apt update && sudo apt install -y build-essential nasm python3 xorriso grub-pc-bin grub-common mtools qemu-system-x86
./build.sh      # compile, check, create build/newos.iso
./test.sh       # host tests, image checks, then a scripted QEMU boot test
./run.sh        # start the OS in QEMU
```

Details and Windows options are in `BUILD.md`.

## Using the desktop

| Action | How |
|---|---|
| Start menu | Click the **N** button, or press Super or Ctrl+Esc; type to search, Enter to launch |
| Open an app | Double-click an icon, or use the start menu |
| Move or resize a window | Drag the title bar, or drag a left, right or bottom edge |
| Maximise or restore | Title-bar button, or double-click the title bar |
| Switch windows | Click the taskbar, or Alt+Tab or Ctrl+Tab |
| Close the active window | Alt+F4 or Ctrl+W |
| Context menu | Right-click the desktop |

In the QEMU window, click once to capture the mouse. Press Ctrl+Alt+G to
release it.

## Where things are

See `ARCHITECTURE.md` for the design and `DEVELOPMENT.md` if you are new to C.
Documentation: `BUILD.md`, `TESTING.md`, `ROADMAP.md`, `CHANGELOG.md`,
`KNOWN_ISSUES.md`.
