global loader                        ; the entry symbol for ELF
global load_gdt                      ; load GDT table
global set_tss_register              ; set tss register to GDT entry
global kernel_execute_user_program   ; execute initial user program from kernel
extern kernel_setup                  ; kernel C entrypoint
extern _paging_kernel_page_directory ; kernel page directory
extern _process_list                 ; process control block array

KERNEL_VIRTUAL_BASE equ 0xC0000000    ; kernel virtual memory
KERNEL_STACK_SIZE   equ 2097152       ; size of stack in bytes
MAGIC_NUMBER        equ 0x1BADB002    ; define the magic number constant
FLAGS               equ 0x0           ; multiboot flags
CHECKSUM            equ -MAGIC_NUMBER ; calculate the checksum (magic number + checksum + flags == 0)


section .bss
align 4                    ; align at 4 bytes
kernel_stack:              ; label points to beginning of memory
    resb KERNEL_STACK_SIZE ; reserve stack for the kernel


section .multiboot  ; GRUB multiboot header
align 4             ; the code must be 4 byte aligned
    dd MAGIC_NUMBER ; write the magic number to the machine code,
    dd FLAGS        ; the flags,
    dd CHECKSUM     ; and the checksum


; start of the text (code) section
section .setup.text 
loader equ (loader_entrypoint - KERNEL_VIRTUAL_BASE)
loader_entrypoint:         ; the loader label (defined as entry point in linker script)
    ; Set CR3 (CPU page register)
    mov eax, _paging_kernel_page_directory - KERNEL_VIRTUAL_BASE
    mov cr3, eax

    ; Use 4 MB paging
    mov eax, cr4
    or  eax, 0x00000010    ; PSE (4 MB paging)
    mov cr4, eax

    ; Enable paging
    mov eax, cr0
    or  eax, 0x80000000    ; PG flag
    mov cr0, eax

    ; Jump into higher half first, cannot use C because call stack is still not working
    lea eax, [loader_virtual]
    jmp eax

loader_virtual:
    mov dword [_paging_kernel_page_directory], 0
    invlpg [0]                                ; Delete identity mapping and invalidate TLB cache for first page
    mov esp, kernel_stack + KERNEL_STACK_SIZE ; Setup stack register to proper location
    call kernel_setup
.loop:
    jmp .loop                                 ; loop forever


section .text
; More details: https://en.wikibooks.org/wiki/X86_Assembly/Protected_Mode
load_gdt:
    cli
    mov  eax, [esp+4]
    lgdt [eax] ; Load GDT from GDTDescriptor, eax at this line will point GDTR location
    
    ; Set bit-0 (Protection Enable bit-flag) in Control Register 0 (CR0)
    ; This is optional, as usually GRUB already start with protected mode flag enabled
    mov  eax, cr0
    or   eax, 1
    mov  cr0, eax

    ; Far jump to update cs register
    ; Warning: Invalid GDT will raise exception in any instruction below
    jmp 0x8:flush_cs
flush_cs:
    ; Update all segment register
    mov ax, 10h
    mov ss, ax
    mov ds, ax
    mov es, ax
    ret


; ------------------------------------------------------------------------
; kernel_execute_user_program
;   Entry: first argument (virtual_addr) is at [esp+4] (cdecl) - UNUSED NOW
;   Behavior:
;     - Load context from _process_list[0].context (Process 0)
;     - Set DS/ES/FS/GS from context segment registers
;     - Prepare stack for iret: push SS, ESP, EFLAGS, CS, EIP
;     - iret to transfer to ring 3
;   NOTE: Context must be initialized by process_create_user_process()
; ------------------------------------------------------------------------
kernel_execute_user_program:
    cli                         ; disable interrupts during transition

    ; Load context base address: &_process_list[0].context
    ; PCB offset: state(4) + context(0)
    ; Context starts at _process_list + 4
    mov  ebx, _process_list
    add  ebx, 4                 ; ebx = &_process_list[0].context

    ; Load segment registers from context
    ; context.ds at offset 46 (skip cpu_register[32] + eip[4] + eflags[4] + page_dir[4] + cs[2])
    movzx eax, word [ebx + 46]  ; context.ds
    mov  ds, ax
    movzx eax, word [ebx + 48]  ; context.es
    mov  es, ax
    movzx eax, word [ebx + 50]  ; context.fs
    mov  fs, ax
    movzx eax, word [ebx + 52]  ; context.gs
    mov  gs, ax

    ; Build iret stack frame
    ; Push SS (context.ss at offset 54)
    movzx eax, word [ebx + 54]
    push eax

    ; Push ESP (cpu_register[4] at offset 16)
    mov  eax, [ebx + 16]
    push eax

    ; Push EFLAGS (context.eflags at offset 36)
    mov  eax, [ebx + 36]
    push eax

    ; Push CS (context.cs at offset 44)
    movzx eax, word [ebx + 44]
    push eax

    ; Push EIP (context.eip at offset 32)
    mov  eax, [ebx + 32]
    push eax

    iret

; ------------------------------------------------------------------------
; set_tss_register: load task register with TSS selector (0x28)
; ------------------------------------------------------------------------
set_tss_register:
    mov ax, 0x28 | 0 ; GDT TSS Selector, ring 0
    ltr ax
    ret
