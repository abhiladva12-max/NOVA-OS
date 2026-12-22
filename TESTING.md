# Testing

`./test.sh` runs three layers. Each proves something different.

| Layer | What runs | What it proves | What it does not prove |
|---|---|---|---|
| 1. Host tests (`tests/host/`) | The portable sources compiled for Linux with AddressSanitizer and UBSan: 405 checks | The logic of formatting, allocators, parsers, decoders, damage tracking, window manager, desktop and apps. Raw PS/2 bytes go through the real decoders, the real queue and the real desktop | Nothing about booting or hardware |
| 2. Image checks (`scripts/check_kernel.py`) | Reads `build/kernel.elf` | Valid Multiboot2 header and checksum, load addresses between 1 and 16 MiB, no segment both writable and executable, no SSE or x87 use, no undefined symbols | That the kernel works |
| 3. QEMU test (`tests/qemu/qemu_test.py`) | Boots the ISO headless, injects keyboard and mouse through QEMU's control socket, reads the serial log | Real boot, kernel self-tests, PS/2 hardware path, interrupts, shutdown | Skipped when QEMU or GRUB tools are missing. **Never run so far** |

## The redraw test

After random sequences of clicks, drags, key presses and window actions, the
screen built from partial updates must equal a full redraw. This found three
real bugs (a leftover toast notification shadow, a stale hover highlight on
the dialog, and the Recent list not repainting). It passed on 7 random
sequences with a comparison after every step, though the committed test
compares every 25th step to stay fast.

## The scripted QEMU run, simulated

The QEMU test script was also run against a stand-in that feeds the same
scripted keys and mouse moves to the desktop code on Linux. It matched every
expected log line, which shows the script's coordinates and expectations
agree with the desktop logic. It did not touch QEMU.

## Your 18 required categories

| # | Category | State |
|---|---|---|
| 1 | Kernel build | Tested: builds without warnings; image checks pass |
| 2 | ISO generation | Written in Makefile; **never run** (tools missing here) |
| 3 | QEMU boot | **Not tested** |
| 4 | CPU exceptions | Boot self-test written (breakpoint); **never run** |
| 5 | Interrupts | Timer self-test written; **never run** |
| 6 | Keyboard events | Decoder host-tested; hardware path untested |
| 7 | Mouse movement | Decoder and desktop host-tested; hardware path untested |
| 8 | Mouse clicks | Host-tested |
| 9 | Window movement | Host-tested |
| 10 | Window resizing | Host-tested |
| 11 | Application focus | Host-tested |
| 12 | Heap allocation | Host-tested including 20,000 random operations; boot self-test never run |
| 13 | Physical pages | Host-tested; boot self-test never run |
| 14 | Disk read/write | Not implemented |
| 15 | Filesystem | Not implemented |
| 16 | Scheduling | Not implemented |
| 17 | Application launch | Host-tested (apps run inside the kernel) |
| 18 | Shutdown/reboot | Dialog logic host-tested; the real power-off and reset code never run |

## Screenshots

The host tests save images to `build/screenshots/` (`.ppm`, and `.png` when
Pillow is installed). They are **rendered by the drawing code on Linux**, not
captured from a running OS. After a QEMU test, `build/qemu-desktop.ppm` is a
real capture.
