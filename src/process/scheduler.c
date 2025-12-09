#include "header/process/scheduler.h"
#include "header/process/process.h"
#include "header/cpu/portio.h"
#include "header/interrupt.h"
#include "header/memory/paging.h"

// External references
extern struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

// Scheduler state
static uint32_t current_running_pid = 0; // PID of currently running process
static bool scheduler_enabled = false;    // Enable scheduler after init process starts

// PIT (Programmable Interval Timer) configuration
#define PIT_MAX_FREQUENCY 1193182
#define PIT_TIMER_FREQUENCY 1000
#define PIT_TIMER_COUNTER (PIT_MAX_FREQUENCY / PIT_TIMER_FREQUENCY)

#define PIT_COMMAND_REGISTER_PIO 0x43
#define PIT_COMMAND_VALUE_BINARY_MODE 0b0
#define PIT_COMMAND_VALUE_OPR_SQUARE_WAVE (0b011 << 1)
#define PIT_COMMAND_VALUE_ACC_LOHIBYTE (0b11 << 4)
#define PIT_COMMAND_VALUE_CHANNEL (0b00 << 6)
#define PIT_COMMAND_VALUE (PIT_COMMAND_VALUE_BINARY_MODE | \
                           PIT_COMMAND_VALUE_OPR_SQUARE_WAVE | \
                           PIT_COMMAND_VALUE_ACC_LOHIBYTE | \
                           PIT_COMMAND_VALUE_CHANNEL)

#define PIT_CHANNEL_0_DATA_PIO 0x40

/**
 * Activate timer interrupt (IRQ0) for scheduler
 */
void activate_timer_interrupt(void) {
    __asm__ volatile("cli");
    
    // Setup how often PIT fire
    uint32_t pit_timer_counter_to_fire = PIT_TIMER_COUNTER;
    out(PIT_COMMAND_REGISTER_PIO, PIT_COMMAND_VALUE);
    out(PIT_CHANNEL_0_DATA_PIO, (uint8_t) (pit_timer_counter_to_fire & 0xFF));
    out(PIT_CHANNEL_0_DATA_PIO, (uint8_t) ((pit_timer_counter_to_fire >> 8) & 0xFF));
    
    // Activate the interrupt - unmask IRQ0 in PIC
    out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_TIMER));
}

/**
 * Initialize scheduler before executing init process 
 */
void scheduler_init(void) {
    // Set initial running process to 0 (init process)
    current_running_pid = 0;
    
    // Scheduler starts disabled - will be enabled after init process starts
    scheduler_enabled = false;
    
    // Activate timer interrupt for preemptive scheduling
    activate_timer_interrupt();
}

/**
 * Enable scheduler (called after init process starts running)
 */
void scheduler_enable(void) {
    scheduler_enabled = true;
}

/**
 * Disable scheduler (used during video playback, etc.)
 */
void scheduler_disable(void) {
    scheduler_enabled = false;
}

/**
 * Check if scheduler is enabled
 */
bool scheduler_is_enabled(void) {
    return scheduler_enabled;
}

/**
 * Save context to current running process
 * 
 * @param ctx Context to save to current running process control block
 */
void scheduler_save_context_to_current_running_pcb(struct Context ctx) {
    // Only save if scheduler is enabled
    if (!scheduler_enabled) {
        return;
    }
    
    // Find the PCB with current_running_pid
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.pid == current_running_pid && 
            _process_list[i].state == PROCESS_STATE_RUNNING) {
            // Save context to this PCB BUT preserve the page-directory pointer
            // (interrupt_frame_to_context_ptr sets page_directory_virtual_addr=NULL)
            for (int r = 0; r < 8; r++) _process_list[i].context.cpu_register[r] = ctx.cpu_register[r];
            _process_list[i].context.eip = ctx.eip;
            _process_list[i].context.eflags = ctx.eflags;
            /* CRITICAL: preserve existing page_directory_virtual_addr - do NOT overwrite with NULL */
            _process_list[i].context.cs = ctx.cs;
            _process_list[i].context.ds = ctx.ds;
            _process_list[i].context.es = ctx.es;
            _process_list[i].context.fs = ctx.fs;
            _process_list[i].context.gs = ctx.gs;
            _process_list[i].context.ss = ctx.ss;
            break;
        }
    }
}

/**
 * Debug helper: Print CR3 register value (for Virtual Address Space debugging)
 * Only compiled when DEBUG_CR3 is defined
 */
#ifdef DEBUG_CR3
#include "header/text/framebuffer.h"

static void scheduler_debug_cr3(const char* label, uint32_t cr3_value, uint8_t row) {
    // Print label character by character
    for (int i = 0; label[i] != '\0' && i < 20; i++) {
        framebuffer_write(row, i, label[i], 0xE, 0);
    }
    
    // Convert CR3 to hex string
    char hex[11] = "0x";
    for (int i = 9; i >= 2; i--) {
        hex[i] = "0123456789ABCDEF"[cr3_value & 0xF];
        cr3_value >>= 4;
    }
    hex[10] = '\0';
    
    // Print hex value
    for (int i = 0; i < 10; i++) {
        framebuffer_write(row, 20 + i, hex[i], 0xF, 0);
    }
}
#endif

/**
 * Round Robin Scheduling Algorithm
 * Select next process to run in circular order
 * 
 * @return Index of next process to run, or -1 if no ready process
 */
static int32_t scheduler_round_robin(void) {
    // Find current running process index
    int32_t current_index = -1;
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.pid == current_running_pid) {
            current_index = i;
            break;
        }
    }
    
    // Start searching from next process (circular)
    int32_t start_index = (current_index + 1) % PROCESS_COUNT_MAX;
    
    // Round-robin: search for next READY process
    for (int count = 0; count < PROCESS_COUNT_MAX; count++) {
        int32_t check_index = (start_index + count) % PROCESS_COUNT_MAX;
        
        if (_process_list[check_index].state == PROCESS_STATE_READY) {
            return check_index;
        }
    }
    
    // If no ready process found, check if current process can continue
    if (current_index >= 0 && 
        _process_list[current_index].state == PROCESS_STATE_RUNNING) {
        return current_index; // Keep running current process
    }
    
    return -1; // No process to run
}

/**
 * Trigger the scheduler algorithm and context switch to new process
 * 
 * Process Switch Protocol (4.2.2.2):
 * 1. Save current process state (RUNNING -> READY)
 * 2. Select next process using scheduling algorithm
 * 3. Update process metadata (state, current_running_pid)
 * 4. Switch virtual address space (CR3 register via paging_use_page_directory)
 * 5. Restore CPU registers (process_context_switch assembly)
 * 
 * This function implements full context switch including:
 * - CPU Register Context (4.2.2.1): All GPRs, EIP, EFLAGS, segments
 * - Virtual Address Space (4.2.2.2): Page directory switch (CR3)
 * 
 * @note This function does NOT return - it jumps to selected process via iret
 */
__attribute__((noreturn)) 
void scheduler_switch_to_next_process(void) {
    // CRITICAL: Disable interrupts during context switch to prevent re-entrancy
    __asm__ volatile("cli");
    
    // Step 1: Save current process state
    // Set current running process to READY (if it was RUNNING)
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].state == PROCESS_STATE_RUNNING) {
            _process_list[i].state = PROCESS_STATE_READY;
            break;
        }
    }
    
    // Step 2: Select next process
    // Use Round Robin algorithm to select next process
    int32_t next_process_index = scheduler_round_robin();
    
    // Debug
    // extern uint8_t fb_cursor_row, fb_cursor_col;
    // extern void fb_puts(uint8_t*, uint8_t*, const char*, uint8_t);
    // extern void fb_put_hex(uint8_t*, uint8_t*, uint32_t, uint8_t);
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[sched] next=", 0x0D);
    // fb_put_hex(&fb_cursor_row, &fb_cursor_col, next_process_index, 0x0D);
    // if (next_process_index >= 0) {
    //     fb_puts(&fb_cursor_row, &fb_cursor_col, " PID=", 0x0D);
    //     fb_put_hex(&fb_cursor_row, &fb_cursor_col, _process_list[next_process_index].metadata.pid, 0x0D);
    // }
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "\n", 0x0D);
    
    if (next_process_index == -1) {
        // No process to run - halt system
        while (1) {
            __asm__ volatile("hlt");
        }
    }
    
    // Step 3: Update process metadata
    // Update state and current running PID
    _process_list[next_process_index].state = PROCESS_STATE_RUNNING;
    current_running_pid = _process_list[next_process_index].metadata.pid;
    
    // Step 4: Switch virtual address space (4.2.2.2)
    // Change CR3 register to point to new process's page directory
    // This switches the entire virtual address space to the new process
    
    // Debug: Print CR3 values before and after switch
    #ifdef DEBUG_CR3
    uint32_t old_cr3, new_cr3;
    __asm__ volatile("mov %%cr3, %0" : "=r"(old_cr3));
    scheduler_debug_cr3("CR3 Before:", old_cr3, 22);
    #endif
    
    paging_use_page_directory(_process_list[next_process_index].context.page_directory_virtual_addr);
    
    // // Debug: show EIP and ESP before context switch
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[sched] EIP=", 0x0D);
    // fb_put_hex(&fb_cursor_row, &fb_cursor_col, _process_list[next_process_index].context.eip, 0x0D);
    // fb_puts(&fb_cursor_row, &fb_cursor_col, " ESP=", 0x0D);
    // fb_put_hex(&fb_cursor_row, &fb_cursor_col, _process_list[next_process_index].context.cpu_register[4], 0x0D);
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "\n", 0x0D);
    
    #ifdef DEBUG_CR3
    __asm__ volatile("mov %%cr3, %0" : "=r"(new_cr3));
    scheduler_debug_cr3("CR3 After: ", new_cr3, 23);
    
    // Print page directory virtual address
    uint32_t pd_addr = (uint32_t)_process_list[next_process_index].context.page_directory_virtual_addr;
    const char *label = "PD Virtual:";
    for (int i = 0; label[i] != '\0'; i++) {
        framebuffer_write(24, i, label[i], 0xE, 0);
    }
    char hex[11] = "0x";
    for (int i = 9; i >= 2; i--) {
        hex[i] = "0123456789ABCDEF"[pd_addr & 0xF];
        pd_addr >>= 4;
    }
    hex[10] = '\0';
    for (int i = 0; i < 10; i++) {
        framebuffer_write(24, 20 + i, hex[i], 0xF, 0);
    }
    #endif
    
    // Debug: Bochs breakpoint for debugger inspection
    #ifdef DEBUG_CONTEXT_SWITCH
    // Breakpoint here to inspect CR3 values in debugger
    __asm__ volatile("xchg %bx, %bx");  // Bochs magic breakpoint
    #endif
    
    // Step 5: Restore CPU registers (4.2.2.1)
    // Load all registers from context and jump to process (via iret)
    // This completes the context switch - does NOT return
    
    // DEBUG: Print context switch counter
    #ifdef DEBUG_CONTEXT_SWITCH_COUNT
    static uint32_t switch_count = 0;
    switch_count++;
    if (switch_count % 1000 == 0) {
        extern void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg);
        char msg[20] = "CS:";
        for (int i = 7; i >= 0; i--) {
            msg[3+7-i] = "0123456789ABCDEF"[(switch_count >> (i*4)) & 0xF];
        }
        for (int i = 0; i < 11; i++) {
            framebuffer_write(0, 60+i, msg[i], 0x0E, 0);
        }
    }
    #endif
    
    // Enable scheduler right before jumping to process
    // Interrupts are still disabled (CLI at start of function)
    // They will be re-enabled by IRET when restoring EFLAGS
    scheduler_enabled = true;
    
    process_context_switch(_process_list[next_process_index].context);
}
