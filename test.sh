#!/usr/bin/env bash
# Run every automated check that this machine can run.
# Exit code: 0 = everything ran and passed, 1 = a failure,
#            2 = passed so far, but the QEMU boot test was SKIPPED.
set -uo pipefail
cd "$(dirname "$0")"

echo "== 1/3 Host tests (logic only, with AddressSanitizer and UBSan)"
mkdir -p build/screenshots
make host-tests || exit 1
./build/host_tests || exit 1

echo
echo "== 2/3 Kernel build and static image checks"
make -j"$(nproc)" kernel || exit 1
python3 scripts/check_kernel.py build/kernel.elf || exit 1

echo
echo "== 3/3 Boot test in QEMU"
if ! command -v qemu-system-x86_64 >/dev/null 2>&1 ||
   ! command -v grub-mkrescue >/dev/null 2>&1; then
    echo "SKIPPED: QEMU or grub-mkrescue is missing. Booting is NOT verified."
    exit 2
fi
./build.sh || exit 1
python3 tests/qemu/qemu_test.py || exit 1
echo
echo "ALL TESTS PASSED"
