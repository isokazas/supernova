[org 0x7c00]
[bits 16]

KERNEL_OFFSET equ 0x1000
VBE_MODE_INFO equ 0x0500
VIDEO_BOOT_INFO equ 0x0600

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x9000
    mov [BOOT_DRIVE], dl
    mov bp, sp

    mov si, MSG_BOOTING
    call print_string

    call load_kernel
    call setup_video_mode
    call switch_to_pm
    jmp $

setup_video_mode:
    ; Start with the text-mode fallback unless VBE setup fully succeeds.
    mov byte [VIDEO_BOOT_INFO + 12], 0

    ; Query VBE mode 0x100 (640x400x8) into low memory.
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

    ; Bit 14 requests a linear framebuffer rather than a banked window.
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

%include "print_string.s"
%include "disk_load.s"
%include "gdt.s"
%include "32bit_switch.s"

[bits 32]
BEGIN_PM:
    call KERNEL_OFFSET
    jmp $

BOOT_DRIVE    db 0
MSG_BOOTING   db "Booting Nitro...", 0xd, 0xa, 0

times 510-($-$$) db 0
dw 0xaa55
