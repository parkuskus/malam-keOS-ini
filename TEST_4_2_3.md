# 4.2.3 Test: Single Process

## Test Stage 1: Timer Interrupt WITHOUT Context Switch

**Expected Behavior:**
- Shell runs normally like Chapter 3
- Timer interrupt fires every 1ms (IRQ0)
- Only PIC ACK is performed (no context switch)
- Shell remains stable for 10+ seconds

**Implementation Status:**
✅ `scheduler_init()` - sets `scheduler_enabled = false`
✅ IRQ0 handler - checks `scheduler_is_enabled()` before context switch
✅ kernel_setup() - uses `scheduler_switch_to_next_process()` for first jump

**Testing Steps:**
```bash
make clean && make disk
qemu-system-i386 -cdrom bin/OS2025.iso -m 128M
```

**Success Criteria:**
1. Shell prompt appears
2. Keyboard input works
3. No crashes or reboots for 10+ seconds
4. Timer interrupt fires silently (1000 times/second)

---

## Test Stage 2: Timer Interrupt WITH Context Switch

**After Stage 1 passes, enable context switching:**

In `interrupt.c`, IRQ0 handler should:
1. ACK the interrupt
2. Convert interrupt frame to context
3. Save context to current running PCB
4. Call `scheduler_switch_to_next_process()`

**Current Implementation:**
```c
case PIC1_OFFSET + IRQ_TIMER:
    pic_ack(IRQ_TIMER);
    if (scheduler_is_enabled()) {
        struct Context current_context = interrupt_frame_to_context(frame);
        scheduler_save_context_to_current_running_pcb(current_context);
        scheduler_switch_to_next_process();  // Does not return
    }
    break;
```

**To Enable:** Call `scheduler_enable()` after process creation

**Expected Behavior:**
- Shell still runs normally
- Context switch happens every 1ms
- Same process keeps running (Round Robin selects same process)
- System stable for 10+ seconds

**Success Criteria:**
1. Shell remains functional
2. No crashes or freezes
3. Context save/restore works correctly
4. Single process continues execution

---

## Current Status: Stage 1 (Scheduler Disabled)

Ready to test!
