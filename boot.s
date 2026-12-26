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
    call set_vbe_640x400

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

set_vbe_640x400:
    mov byte [VIDEO_BOOT_INFO + 12], 0

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ax, 0x4F01
    mov cx, 0x0100
    mov di, VBE_MODE_INFO
    int 0x10
    cmp ax, 0x004F
    jne .done

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ax, [VBE_MODE_INFO]
    and ax, 0x0091
    cmp ax, 0x0091
    jne .done
    cmp word [VBE_MODE_INFO + 18], 640
    jne .done
    cmp word [VBE_MODE_INFO + 20], 400
    jne .done
    cmp byte [VBE_MODE_INFO + 25], 8
    jne .done
    cmp byte [VBE_MODE_INFO + 27], 4
    jne .done
    cmp word [VBE_MODE_INFO + 16], 640
    jb .done

    mov ax, 0x4F02
    mov bx, 0x4100
    int 0x10
    cmp ax, 0x004F
    jne .done

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ax, [VBE_MODE_INFO + 16]
    mov [VIDEO_BOOT_INFO], ax
    mov ax, [VBE_MODE_INFO + 18]
    mov [VIDEO_BOOT_INFO + 2], ax
    mov ax, [VBE_MODE_INFO + 20]
    mov [VIDEO_BOOT_INFO + 4], ax
    mov word [VIDEO_BOOT_INFO + 6], 8
    mov eax, [VBE_MODE_INFO + 40]
    mov [VIDEO_BOOT_INFO + 8], eax
    mov byte [VIDEO_BOOT_INFO + 12], 1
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
MSG_BOOTING   db "Booting Nitro...", 0xd, 0xa, 0

 times 510-($-$$) db 0
dw 0xaa55
