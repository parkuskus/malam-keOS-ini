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
            // Save context to this PCB
            _process_list[i].context = ctx;
            break;
        }
    }
}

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
 */
__attribute__((noreturn)) 
void scheduler_switch_to_next_process(void) {
    // Set current running process to READY (if it was RUNNING)
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].state == PROCESS_STATE_RUNNING) {
            _process_list[i].state = PROCESS_STATE_READY;
            break;
        }
    }
    
    // Use Round Robin algorithm to select next process
    int32_t next_process_index = scheduler_round_robin();
    
    if (next_process_index == -1) {
        // No process to run - halt system
        while (1) {
            __asm__ volatile("hlt");
        }
    }
    
    // Update state and current running PID
    _process_list[next_process_index].state = PROCESS_STATE_RUNNING;
    current_running_pid = _process_list[next_process_index].metadata.pid;
    
    // Switch to process's page directory
    paging_use_page_directory(_process_list[next_process_index].context.page_directory_virtual_addr);
    
    // Context switch to the selected process
    process_context_switch(_process_list[next_process_index].context);
}
