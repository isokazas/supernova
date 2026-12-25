[bits 32]

extern kernel_main

global _start
_start:
    ; Initialize stack
    mov esp, 0x8000
    mov ebp, esp

    call kernel_main
    jmp $
