#include "header/process/scheduler.h"
#include "header/process/process.h"
#include "header/cpu/portio.h"
#include "header/interrupt.h"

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
    // Activate timer interrupt for preemptive scheduling
    activate_timer_interrupt();
}

/**
 * Save context to current running process
 * 
 * @param ctx Context to save to current running process control block
 */
void scheduler_save_context_to_current_running_pcb(struct Context ctx) {
    // TODO: Implementation will be added when scheduler algorithm is implemented
    (void) ctx; // Suppress unused parameter warning
}

/**
 * Trigger the scheduler algorithm and context switch to new process
 */
__attribute__((noreturn)) 
void scheduler_switch_to_next_process(void) {
    // TODO: Implementation will be added when scheduler algorithm is implemented
    while (1) {
        __asm__ volatile("hlt");
    }
}
