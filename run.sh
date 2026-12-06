#!/usr/bin/env bash
# Start the OS in QEMU. No disk is attached: only the ISO, in a virtual CD.
#   ./run.sh          normal window
#   ./run.sh --vnc    no window; connect a VNC viewer to localhost:5900
#   ./run.sh --debug  wait for GDB on localhost:1234
set -euo pipefail
cd "$(dirname "$0")"

if [[ ! -f build/newos.iso ]]; then
    echo "build/newos.iso not found. Run ./build.sh first."
    exit 1
fi
if ! command -v qemu-system-x86_64 >/dev/null 2>&1; then
    echo "QEMU is not installed: sudo apt install -y qemu-system-x86"
    exit 1
fi

args=(-cdrom build/newos.iso -boot d -m 512M -vga std
      -rtc base=localtime -serial stdio)

for option in "$@"; do
    case "$option" in
        --vnc) args+=(-display none -vnc 127.0.0.1:0) ;;
        --debug)
            args+=(-s -S -no-reboot -no-shutdown)
            echo "Waiting for GDB. In another terminal:"
            echo "  gdb build/kernel.elf -ex 'target remote :1234' -ex 'hbreak kmain' -ex c"
            ;;
        *) echo "unknown option: $option"; exit 1 ;;
    esac
done

echo "Click inside the window to capture the mouse; Ctrl+Alt+G releases it."
exec qemu-system-x86_64 "${args[@]}"
