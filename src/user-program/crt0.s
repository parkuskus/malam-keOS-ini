global _start
extern main

section .text
_start:
    call main
    mov ebx, eax      ; Pass return value as exit code
    mov eax, 10       ; Syscall 10 = exit
    int 0x30          ; Execute syscall
    jmp $             ; Should never reach here, but just in case
