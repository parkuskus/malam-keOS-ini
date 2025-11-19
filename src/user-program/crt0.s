global _start
extern main

section .text
_start:
    call main
    mov ebx, eax        ; Move main() return value to ebx
    mov eax, 10         ; Syscall number for exit
    int 0x30            ; Call kernel to terminate process
    jmp $               ; Infinite loop (should never reach here)
