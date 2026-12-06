#!/usr/bin/env python3
"""Static checks on the linked kernel. These do NOT prove that it boots."""
import re
import struct
import subprocess
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "build/kernel.elf"
data = open(path, "rb").read()
failures = []


def check(name, ok, detail=""):
    print("  %-42s %s %s" % (name, "PASS" if ok else "FAIL", detail))
    if not ok:
        failures.append(name)


check("ELF64 x86-64 executable",
      data[:5] == b"\x7fELF\x02" and struct.unpack_from("<H", data, 18)[0] == 62)

entry, phoff = struct.unpack_from("<QQ", data, 24)
phentsize, phnum = struct.unpack_from("<HH", data, 54)
loads = []
for i in range(phnum):
    p_type, flags, off, vaddr, paddr, filesz, memsz, _ = struct.unpack_from(
        "<IIQQQQQQ", data, phoff + i * phentsize)
    if p_type == 1:
        loads.append((flags, off, vaddr, paddr, filesz, memsz))

check("entry point is in low, loadable, executable memory",
      any(f & 1 and p <= entry < p + m for f, _, _, p, _, m in loads),
      hex(entry))
check("segments load between 1 MiB and 16 MiB",
      all(0x100000 <= p and p + m <= 0x1000000 for _, _, _, p, _, m in loads))
spans = sorted((p, p + m) for _, _, _, p, _, m in loads)
check("segments do not overlap",
      all(a[1] <= b[0] for a, b in zip(spans, spans[1:])))
check("no segment is both writable and executable",
      not any(f & 1 and f & 2 for f, *_ in loads))

magic = struct.pack("<I", 0xE85250D6)
at = next((o for o in range(0, 32768, 8) if data[o:o + 4] == magic), None)
check("Multiboot2 header within first 32 KiB", at is not None)
if at is not None:
    _, arch, length, checksum = struct.unpack_from("<IIII", data, at)
    check("Multiboot2 checksum",
          (0xE85250D6 + arch + length + checksum) % (1 << 32) == 0)
    off, tags = at + 16, []
    while off < at + length:
        tag, _, size = struct.unpack_from("<HHI", data, off)
        tags.append((tag, size))
        if tag == 0 or size < 8:
            break
        off += (size + 7) & ~7
    check("framebuffer request and end tag",
          (5, 20) in tags and tags[-1] == (0, 8) and off + 8 == at + length)


def run(*cmd):
    return subprocess.run(cmd, check=True, capture_output=True,
                          text=True).stdout


asm = run("objdump", "-d", "--no-show-raw-insn", path)
bad = re.findall(r"%[xyz]mm\d+|%mm[0-7]\b|%st\(", asm)
check("no SSE/MMX/x87 registers used", not bad, str(bad[:3]) if bad else "")
undefined = run("nm", "-u", path).strip()
check("no undefined symbols", not undefined, undefined)

print("kernel size: %d bytes of loadable data, %d bytes in memory"
      % (sum(s[4] for s in loads), sum(s[5] for s in loads)))
sys.exit(1 if failures else 0)
