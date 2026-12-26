[org 0x7c00]
[bits 16]

KERNEL_OFFSET equ 0x10000
VBE_MODE_INFO equ 0x0500
VIDEO_BOOT_INFO equ 0x0600
E820_MAP_INFO equ 0x0700
E820_MAP_ENTRIES equ 0x0708
E820_MAX_ENTRIES equ 32
E820_ENTRY_SIZE equ 24

    ; BIOS does not guarantee these segment registers or the stack.
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7c00
    sti

    mov [BOOT_DRIVE], dl

    mov si, MSG_BOOTING
    call print_string

    call collect_e820_map
    call set_vbe_mode

    call load_kernel
    call switch_to_pm
    jmp $

%include "print_string.s"
%include "disk_load.s"
%include "gdt.s"
%include "32bit_switch.s"

; 32bit_switch.s leaves NASM in [bits 32]. This routine runs before
; protected mode, so explicitly assemble it as 16-bit real-mode code.
[bits 16]
collect_e820_map:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov dword [E820_MAP_INFO], 0
    mov dword [E820_MAP_INFO + 4], E820_ENTRY_SIZE
    xor ebx, ebx
.next:
    mov di, [E820_MAP_INFO]
    cmp di, E820_MAX_ENTRIES
    jae .done
    imul di, E820_ENTRY_SIZE
    add di, E820_MAP_ENTRIES
    mov dword [es:di + 20], 1
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov ecx, E820_ENTRY_SIZE
    int 0x15
    jc .done
    cmp eax, 0x534D4150
    jne .done
    cmp ecx, 20
    jb .done
    xor ax, ax
    mov ds, ax
    mov es, ax
    inc dword [E820_MAP_INFO]
    test ebx, ebx
    jnz .next
.done:
    xor ax, ax
    mov ds, ax
    mov es, ax
    ret

set_vbe_mode:
    mov byte [VIDEO_BOOT_INFO + 12], 0
    mov word [VBE_SELECTED_MODE], 0x0105
.try_mode:

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ax, 0x4F01
    mov cx, [VBE_SELECTED_MODE]
    mov di, VBE_MODE_INFO
    int 0x10
    cmp ax, 0x004F
    jne .fallback

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ax, [VBE_MODE_INFO]
    and ax, 0x0091
    cmp ax, 0x0091
    jne .fallback
    cmp byte [VBE_MODE_INFO + 25], 8
    jne .fallback
    cmp byte [VBE_MODE_INFO + 27], 4
    jne .fallback
    mov ax, [VBE_MODE_INFO + 16]
    cmp ax, [VBE_MODE_INFO + 18]
    jb .fallback
    mov eax, [VBE_MODE_INFO + 40]
    test eax, eax
    jz .fallback

    mov ax, 0x4F02
    mov bx, [VBE_SELECTED_MODE]
    or bx, 0x4000
    int 0x10
    cmp ax, 0x004F
    jne .fallback

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov si, VBE_MODE_INFO + 16
    mov di, VIDEO_BOOT_INFO
    mov cx, 3
    rep movsw
    mov word [VIDEO_BOOT_INFO + 6], 8
    mov eax, [VBE_MODE_INFO + 40]
    mov [VIDEO_BOOT_INFO + 8], eax
    mov byte [VIDEO_BOOT_INFO + 12], 1
    jmp .done
.fallback:
    xor ax, ax
    mov ds, ax
    mov es, ax
    cmp word [VBE_SELECTED_MODE], 0x0100
    je .done
    mov word [VBE_SELECTED_MODE], 0x0100
    jmp .try_mode
.done:
    xor ax, ax
    mov ds, ax
    mov es, ax
    ret

[bits 32]
BEGIN_PM:
    ; The kernel is linked and loaded at physical address 0x10000.
    mov eax, KERNEL_OFFSET
    call eax
    jmp $

BOOT_DRIVE    db 0
VBE_SELECTED_MODE dw 0
MSG_BOOTING   db "Booting Nitro...", 0xd, 0xa, 0

 times 510-($-$$) db 0
dw 0xaa55
