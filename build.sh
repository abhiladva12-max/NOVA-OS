#!/usr/bin/env bash
# Compile the kernel and create the bootable ISO (build/newos.iso).
set -euo pipefail
cd "$(dirname "$0")"

APT="sudo apt update && sudo apt install -y build-essential nasm python3 xorriso grub-pc-bin grub-common mtools qemu-system-x86"

missing=()
for tool in gcc ld make nasm python3 objdump nm; do
    command -v "$tool" >/dev/null 2>&1 || missing+=("$tool")
done
if ((${#missing[@]})); then
    echo "ERROR: missing tools: ${missing[*]}"
    echo "Install everything with:"
    echo "  $APT"
    exit 1
fi

echo "== Compiling and linking the kernel"
make -j"$(nproc)" kernel

echo "== Checking the kernel image"
python3 scripts/check_kernel.py build/kernel.elf

missing=()
for tool in grub-mkrescue xorriso mformat; do
    command -v "$tool" >/dev/null 2>&1 || missing+=("$tool")
done
[[ -d /usr/lib/grub/i386-pc ]] || missing+=("grub-pc-bin")
if ((${#missing[@]})); then
    echo
    echo "The kernel was built, but NO ISO was created. Missing: ${missing[*]}"
    echo "Install with:"
    echo "  $APT"
    exit 2
fi

echo "== Creating the ISO"
make iso
echo "OK: build/newos.iso"
