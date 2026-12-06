# Use ./build.sh, ./run.sh and ./test.sh; they call these targets.
CC := gcc
LD := ld
NASM := nasm
BUILD := build

CFLAGS := -std=gnu11 -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
          -fcf-protection=none -mcmodel=kernel -mno-red-zone \
          -mgeneral-regs-only -fno-asynchronous-unwind-tables \
          -fno-tree-loop-distribute-patterns -fno-omit-frame-pointer \
          -O2 -g -Wall -Wextra -Iinclude -Igraphics -MMD -MP

# Hardware-independent code: built into the kernel AND into the host tests.
PORTABLE_C := kernel/lib/string.c kernel/lib/printf.c kernel/lib/log.c \
              kernel/memory/pmm.c kernel/memory/heap.c kernel/bootinfo.c \
              $(wildcard input/*.c graphics/*.c compositor/*.c \
                         window-manager/*.c desktop/*.c applications/*.c)
# Code that touches hardware: kernel only.
HARDWARE_C := kernel/main.c kernel/panic.c kernel/sysapi.c \
              kernel/memory/vmm.c \
              $(wildcard kernel/arch/x86_64/*.c kernel/drivers/*.c)
ASM := $(wildcard boot/*.asm kernel/arch/x86_64/*.asm)

OBJS := $(patsubst %.asm,$(BUILD)/obj/%.asm.o,$(ASM)) \
        $(patsubst %.c,$(BUILD)/obj/%.o,$(PORTABLE_C) $(HARDWARE_C))

HOST_CFLAGS := -std=gnu11 -DHOSTED -Iinclude -Igraphics -g -O1 -Wall -Wextra \
               -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: kernel iso host-tests clean

kernel: $(BUILD)/kernel.elf
iso: $(BUILD)/newos.iso
host-tests: $(BUILD)/host_tests

$(BUILD)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/obj/%.asm.o: %.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 -g -F dwarf $< -o $@

$(BUILD)/kernel.elf: $(OBJS) kernel/linker.ld
	$(LD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T kernel/linker.ld \
	    -o $@ $(OBJS)

$(BUILD)/newos.iso: $(BUILD)/kernel.elf boot/grub.cfg
	rm -rf $(BUILD)/iso
	mkdir -p $(BUILD)/iso/boot/grub
	cp $(BUILD)/kernel.elf $(BUILD)/iso/boot/kernel.elf
	cp boot/grub.cfg $(BUILD)/iso/boot/grub/grub.cfg
	grub-mkrescue -o $@ $(BUILD)/iso

$(BUILD)/host_tests: $(PORTABLE_C) $(wildcard tests/host/*.c include/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(HOST_CFLAGS) $(PORTABLE_C) $(wildcard tests/host/*.c) -o $@

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
