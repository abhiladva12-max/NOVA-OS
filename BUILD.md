# Building and running

## 1. Install the tools (Ubuntu or WSL2 Ubuntu)

```
sudo apt update && sudo apt install -y build-essential nasm python3 xorriso grub-pc-bin grub-common mtools qemu-system-x86
```

`build.sh` checks for them and prints this command if something is missing.
Optional: `python3-pil` (only for PNG screenshots and regenerating the font).

## 2. The four commands

| Command | What it does |
|---|---|
| `./build.sh` | Compiles the kernel, checks the image (`scripts/check_kernel.py`), creates `build/newos.iso`. Exit code 2 means the kernel built but the ISO tools are missing |
| `./run.sh` | Starts QEMU with 512 MB RAM, a virtual CD with the ISO and no hard disk, so nothing on your computer can be touched. Options: `--vnc`, `--debug` |
| `./test.sh` | Host tests, image checks and the scripted QEMU boot test. Exit code 2 means the QEMU test was skipped |
| `./clean.sh` | Deletes the `build/` folder only |

## 3. Seeing the window on Windows 10

QEMU needs somewhere to show its window. Choose one:

**A. Windows QEMU build (most predictable).** Install QEMU for Windows from
qemu.org, copy `build/newos.iso` to a Windows folder, and in PowerShell run:

```
& "C:\Program Files\qemu\qemu-system-x86_64.exe" -cdrom newos.iso -boot d -m 512M -vga std -rtc base=localtime -serial stdio
```

**B. WSLg.** Microsoft's documentation says Linux GUI apps work on Windows 10
build 19044 or later, and you may need `wsl --update` in PowerShell. Then
`./run.sh` shows a window directly. I could not test this, and the mouse
capture under WSLg may be awkward.

**C. VNC.** `./run.sh --vnc`, then connect a VNC viewer on Windows to
`localhost:5900`. Mouse movement over VNC may feel different from a
captured mouse.

Without KVM, which WSL2 normally lacks, QEMU emulates in software. Booting
takes longer, but it works.

## 4. Debugging

Serial output (everything starting with `[`) appears in the terminal that ran
`./run.sh`. For GDB: `./run.sh --debug`, then in another terminal:

```
gdb build/kernel.elf -ex 'target remote :1234' -ex 'hbreak kmain' -ex c
```

## 5. Troubleshooting

| Problem | Cause and fix |
|---|---|
| `build/newos.iso not found` | Run `./build.sh` first |
| `grub-mkrescue: ... xorriso not found` | Install `xorriso` and `mtools` |
| `cannot find /usr/lib/grub/i386-pc` | Install `grub-pc-bin` |
| Black window, nothing on serial | GRUB did not load the kernel. Run `./run.sh` and note the last text you see; send it to me |
| `PANIC:` on serial or a red screen | Read the message; it names the cause. Send it to me |
| Mouse stuck inside the window | Ctrl+Alt+G releases it |
