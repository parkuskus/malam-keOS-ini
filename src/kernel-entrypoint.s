global loader                        ; the entry symbol for ELF
global load_gdt                      ; load GDT table
global set_tss_register              ; set tss register to GDT entry
global kernel_execute_user_program   ; execute initial user program from kernel
global process_context_switch        ; context switch to process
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

; ------------------------------------------------------------------------
; process_context_switch
;   Perform context switch to a process by loading all registers from Context struct
;   Entry: Context struct is passed by value on stack (cdecl)
;   This function does NOT return - it jumps to the process
;
;   Context struct layout (56 bytes total):
;     +0:  cpu_register[8] = 32 bytes (EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI)
;     +32: eip = 4 bytes
;     +36: eflags = 4 bytes
;     +40: page_directory_virtual_addr = 4 bytes (not used here, already switched)
;     +44: cs = 2 bytes
;     +46: ds = 2 bytes
;     +48: es = 2 bytes
;     +50: fs = 2 bytes
;     +52: gs = 2 bytes
;     +54: ss = 2 bytes
; ------------------------------------------------------------------------
process_context_switch:
    ; Step 0: Disable interrupts during context switch
    cli

    ; DEBUG: Uncomment to add breakpoint before context switch
    ; xchg bx, bx                 ; Bochs magic breakpoint

    ; Step 1: Save base address of Context struct (passed by value on stack)
    ; cdecl convention: first argument at [esp+4] after return address
    mov  ebp, esp               ; Save current stack pointer
    add  ebp, 4                 ; ebp now points to start of Context struct (56 bytes)

    ; Step 2: Setup iret stack frame (must be done before loading registers)
    ; iret expects: [SS] [ESP] [EFLAGS] [CS] [EIP] (from top of stack)
    
    ; Push SS (context.ss at offset 54)
    movzx eax, word [ebp + 54]
    push eax

    ; Push ESP (cpu_register[4] at offset 16)
    mov  eax, [ebp + 16]
    push eax

    ; Push EFLAGS (context.eflags at offset 36)
    mov  eax, [ebp + 36]
    push eax

    ; Push CS (context.cs at offset 44)
    movzx eax, word [ebp + 44]
    push eax

    ; Push EIP (context.eip at offset 32)
    mov  eax, [ebp + 32]
    push eax

    ; Step 3: Load all registers from ctx
    ; Load segment registers first (using eax as temporary)
    movzx eax, word [ebp + 46]  ; context.ds at offset 46
    mov  ds, ax
    movzx eax, word [ebp + 48]  ; context.es at offset 48
    mov  es, ax
    movzx eax, word [ebp + 50]  ; context.fs at offset 50
    mov  fs, ax
    movzx eax, word [ebp + 52]  ; context.gs at offset 52
    mov  gs, ax

    ; Load general purpose registers (careful with order to avoid conflicts)
    ; Load non-conflicting registers first
    mov  ecx, [ebp + 4]         ; cpu_register[1] = ECX at offset 4
    mov  edx, [ebp + 8]         ; cpu_register[2] = EDX at offset 8
    mov  ebx, [ebp + 12]        ; cpu_register[3] = EBX at offset 12
    mov  esi, [ebp + 24]        ; cpu_register[6] = ESI at offset 24
    mov  edi, [ebp + 28]        ; cpu_register[7] = EDI at offset 28
    
    ; Load EAX and EBP last (we're using them for indexing)
    mov  eax, [ebp + 0]         ; cpu_register[0] = EAX at offset 0
    mov  ebp, [ebp + 20]        ; cpu_register[5] = EBP at offset 20 (load last!)
    
    ; Note: ESP (cpu_register[4]) is NOT loaded here - iret will load it from stack

    ; Step 4: Cleanup - none needed, all registers loaded

    ; Step 5: Jump to process via iret
    ; This will:
    ; 1. Pop EIP from stack -> set instruction pointer
    ; 2. Pop CS from stack -> set code segment
    ; 3. Pop EFLAGS from stack -> restore flags (including interrupt enable)
    ; 4. Pop ESP from stack -> set stack pointer
    ; 5. Pop SS from stack -> set stack segment
    ; 6. Switch privilege level if CS.RPL != current CPL
    iret
