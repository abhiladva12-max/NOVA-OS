; Multiboot2 entry point.
;
; GRUB leaves the CPU in 32-bit protected mode with paging off, EAX = magic and
; EBX = physical address of the boot information. This file builds temporary
; page tables, switches to 64-bit long mode and calls kmain() in the higher half.
;
; Temporary mappings (2 MiB pages, replaced later by vmm_init):
;   0x0000000000000000 -> physical 0..4 GiB   (identity, needed for the switch)
;   0xFFFF800000000000 -> physical 0..4 GiB   (direct map)
;   0xFFFFFFFF80000000 -> physical 0..1 GiB   (kernel image)

global _start
extern kmain
global kernel_stack_top

MB2_MAGIC equ 0xE85250D6

section .multiboot2 progbits alloc noexec nowrite align=8
mb2_start:
    dd MB2_MAGIC
    dd 0                                    ; architecture: i386
    dd mb2_end - mb2_start
    dd 0x100000000 - (MB2_MAGIC + (mb2_end - mb2_start))
align 8
    dw 5                                    ; tag: preferred framebuffer
    dw 0
    dd 20
    dd 1024
    dd 768
    dd 32
align 8
    dw 0                                    ; end tag
    dw 0
    dd 8
mb2_end:

section .boot.text progbits alloc exec nowrite align=16
bits 32
_start:
    cli
    cld
    mov esp, boot_stack_top
    mov [boot_magic], eax
    mov [boot_info], ebx

    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb no_long_mode
    mov eax, 0x80000001
    cpuid
    test edx, 1 << 29                       ; long mode available?
    jz no_long_mode
    mov [boot_features], edx

    ; clear the 7 page-table pages
    mov edi, boot_pml4
    xor eax, eax
    mov ecx, (7 * 4096) / 4
    rep stosd

    mov eax, boot_pdpt_low
    or eax, 3                               ; present | writable
    mov [boot_pml4 + 0 * 8], eax
    mov [boot_pml4 + 256 * 8], eax
    mov eax, boot_pdpt_high
    or eax, 3
    mov [boot_pml4 + 511 * 8], eax

    xor ecx, ecx
.fill_pdpt:
    mov eax, ecx
    shl eax, 12
    add eax, boot_pd
    or eax, 3
    mov [boot_pdpt_low + ecx * 8], eax
    inc ecx
    cmp ecx, 4
    jne .fill_pdpt

    mov eax, boot_pd
    or eax, 3
    mov [boot_pdpt_high + 510 * 8], eax

    xor ecx, ecx
.fill_pd:
    mov eax, ecx
    shl eax, 21
    or eax, 0x83                            ; present | writable | 2 MiB
    mov [boot_pd + ecx * 8], eax
    inc ecx
    cmp ecx, 2048
    jne .fill_pd

    mov eax, cr4
    or eax, 1 << 5                          ; PAE
    mov cr4, eax

    mov eax, boot_pml4
    mov cr3, eax

    mov ecx, 0xC0000080                     ; EFER
    rdmsr
    or eax, 1 << 8                          ; LME
    test dword [boot_features], 1 << 20     ; NX supported?
    jz .no_nx
    or eax, 1 << 11                         ; NXE
.no_nx:
    wrmsr

    mov eax, cr0
    or eax, (1 << 31) | (1 << 16)           ; paging | write-protect
    mov cr0, eax

    lgdt [boot_gdt_ptr]
    jmp 0x08:long_mode_entry

no_long_mode:
    mov dword [0xB8000], 0x4F4F4F4E         ; "NO" in VGA text memory
    mov dword [0xB8004], 0x4F344F36         ; "64"
.halt:
    cli
    hlt
    jmp .halt

bits 64
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    mov rax, higher_half_entry
    jmp rax

section .boot.data progbits alloc noexec write align=8
boot_gdt:
    dq 0
    dq 0x00AF9A000000FFFF                   ; 64-bit code
    dq 0x00CF92000000FFFF                   ; data
boot_gdt_ptr:
    dw boot_gdt_ptr - boot_gdt - 1
    dd boot_gdt
boot_magic:    dd 0
boot_info:     dd 0
boot_features: dd 0

section .boot.bss nobits alloc noexec write align=4096
boot_pml4:      resb 4096
boot_pdpt_low:  resb 4096
boot_pdpt_high: resb 4096
boot_pd:        resb 4096 * 4
boot_stack:     resb 16384
boot_stack_top:

section .text
bits 64
higher_half_entry:
    mov rsp, kernel_stack_top
    xor ebp, ebp
    mov rax, boot_magic
    mov edi, [rax]
    mov rax, boot_info
    mov esi, [rax]
    call kmain
.hang:
    cli
    hlt
    jmp .hang

section .bss
align 16
kernel_stack: resb 65536
kernel_stack_top:
