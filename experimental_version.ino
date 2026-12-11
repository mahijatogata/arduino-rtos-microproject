/*
 * ============================================================================
 *  BARE-METAL RTOS ON ATmega328P (Arduino Uno)  —  5th Semester Mini Project
 * ============================================================================
 *
 *  WHAT THIS IS, IN PLAIN WORDS:
 *  Normally an Arduino runs ONE program, one step after another. Real
 *  computers can run MANY programs "at the same time" by rapidly switching
 *  between them — so fast it looks simultaneous. That switching is done by
 *  an Operating System. This sketch IS a tiny operating system: we are
 *  writing the scheduler ourselves, using nothing but a hardware timer and
 *  direct CPU register manipulation. No Arduino OS, no external RTOS
 *  library — just us and the chip.
 *
 *  THE BIG IDEA:
 *   - Timer1 is set up to interrupt the CPU exactly every 1 millisecond.
 *     This interrupt is the "heartbeat" of our OS — every 1ms, the CPU
 *     is forced to stop whatever it's doing and let our code decide what
 *     runs next.
 *   - Every "task" (Task1, Task2, Task3) is just a normal C function with
 *     an infinite loop inside it. Each one blinks its own LED at its own
 *     speed.
 *   - Each task gets its OWN private slice of memory to use as its stack
 *     (a scratchpad for its variables and call history).
 *   - When the timer interrupts, we save EVERY SINGLE CPU register (32 of
 *     them!) onto the current task's stack, decide which task should run
 *     next, then load THAT task's saved registers back into the CPU. This
 *     is called a "context switch." From the task's point of view, it just
 *     froze for a moment and unfroze later — it has no idea it was ever
 *     paused.
 *
 *  HARDWARE WIRING (see the wiring diagram / report for a picture):
 *   Arduino Pin D2  -> 220ohm resistor -> LED1 (anode) -> LED1 cathode -> GND
 *   Arduino Pin D3  -> 220ohm resistor -> LED2 (anode) -> LED2 cathode -> GND
 *   Arduino Pin D4  -> 220ohm resistor -> LED3 (anode) -> LED3 cathode -> GND
 *   Arduino Pin D5  -> Button 1 (other leg to 5V) -> 10k resistor to GND
 *   Arduino Pin D6  -> Button 2 (other leg to 5V) -> 10k resistor to GND
 *   D0/D1 are left alone — they're the USB serial link, used automatically.
 *
 *  WHAT YOU'LL SEE WHEN IT RUNS:
 *   - LED1 blinks every 200ms   (Task 1)
 *   - LED2 blinks every 500ms   (Task 2)
 *   - LED3 blinks every 1000ms  (Task 3)
 *   - All three blink independently, at the same time, on one single-core
 *     chip that can technically only do one thing at a time. That's the OS
 *     working.
 *   - Open Serial Monitor at 9600 baud to see live task/tick telemetry.
 *   - Press Button 1 to pause Task 1 (its LED freezes). Press Button 2 to
 *     resume it.
 * ============================================================================
 */

#include <avr/io.h>
#include <avr/interrupt.h>

// ---------------------------------------------------------------------------
// SECTION 1: CONFIGURATION
// ---------------------------------------------------------------------------
#define NUM_TASKS    3
#define STACK_SIZE   200   // bytes of private stack given to each task

// The 3 possible situations a task can be in:
//   READY     - waiting for its turn, could run right now
//   RUNNING   - is THE task currently executing on the CPU
//   WAITING   - called os_delay(), sleeping for N more ticks
//   SUSPENDED - manually paused by a button press, won't run until resumed
typedef enum { READY, RUNNING, WAITING, SUSPENDED } task_state_t;

// The Task Control Block (TCB): one of these exists per task and holds
// everything the OS needs to know about it.
typedef struct {
    uint8_t *sp;                     // this task's saved stack pointer
    volatile task_state_t state;     // what the task is doing right now
    volatile uint16_t delay_ticks;   // ticks left before waking up (if WAITING)
} TCB;

TCB tasks[NUM_TASKS];
uint8_t task_stack[NUM_TASKS][STACK_SIZE];   // private memory for tasks 2 & 3

volatile uint8_t  current_task = 0;   // index of the task running right now
volatile uint32_t tick_count   = 0;   // total 1ms ticks since power-on

// Button edge-detection memory (so a single press only triggers once)
volatile uint8_t btn1_prev = 0, btn2_prev = 0;

// A tiny "semaphore" — a shared flag that only one task may hold at a time.
// We use it so Task1/Task2/Task3 don't scribble over each other's Serial
// output mid-print (a classic race condition — this is the bonus feature).
volatile uint8_t serial_lock = 0;

void task1(void);
void task2(void);
void task3(void);

// ---------------------------------------------------------------------------
// SECTION 2: SAVE / RESTORE ALL 32 CPU REGISTERS
// ---------------------------------------------------------------------------
// This is the heart of "context switching." The AVR chip has 32 general
// registers (r0-r31) plus a status register (SREG). To pause a task and
// come back to it later with everything exactly as it was, we must save
// literally all of them onto ITS stack, and later pop them all back off.
// The order we push in MUST be the exact reverse of the order we pop in.

#define portSAVE_CONTEXT() \
asm volatile ( \
    "push r0                \n\t" \
    "in   r0, __SREG__      \n\t" \
    "cli                    \n\t" \
    "push r0                \n\t" \
    "push r1                \n\t" \
    "clr  r1                \n\t" \
    "push r2  \n\t" "push r3  \n\t" "push r4  \n\t" "push r5  \n\t" \
    "push r6  \n\t" "push r7  \n\t" "push r8  \n\t" "push r9  \n\t" \
    "push r10 \n\t" "push r11 \n\t" "push r12 \n\t" "push r13 \n\t" \
    "push r14 \n\t" "push r15 \n\t" "push r16 \n\t" "push r17 \n\t" \
    "push r18 \n\t" "push r19 \n\t" "push r20 \n\t" "push r21 \n\t" \
    "push r22 \n\t" "push r23 \n\t" "push r24 \n\t" "push r25 \n\t" \
    "push r26 \n\t" "push r27 \n\t" "push r28 \n\t" "push r29 \n\t" \
    "push r30 \n\t" "push r31 \n\t" \
    ::)

#define portRESTORE_CONTEXT() \
asm volatile ( \
    "pop  r31 \n\t" "pop  r30 \n\t" "pop  r29 \n\t" "pop  r28 \n\t" \
    "pop  r27 \n\t" "pop  r26 \n\t" "pop  r25 \n\t" "pop  r24 \n\t" \
    "pop  r23 \n\t" "pop  r22 \n\t" "pop  r21 \n\t" "pop  r20 \n\t" \
    "pop  r19 \n\t" "pop  r18 \n\t" "pop  r17 \n\t" "pop  r16 \n\t" \
    "pop  r15 \n\t" "pop  r14 \n\t" "pop  r13 \n\t" "pop  r12 \n\t" \
    "pop  r11 \n\t" "pop  r10 \n\t" "pop  r9  \n\t" "pop  r8  \n\t" \
    "pop  r7  \n\t" "pop  r6  \n\t" "pop  r5  \n\t" "pop  r4  \n\t" \
    "pop  r3  \n\t" "pop  r2  \n\t" \
    "pop  r1                 \n\t" \
    "pop  r0                 \n\t" \
    "out  __SREG__, r0       \n\t" \
    "pop  r0                 \n\t" \
    ::)

// ---------------------------------------------------------------------------
// SECTION 3: PRE-LOAD A TASK'S STACK SO IT CAN BE STARTED "COLD"
// ---------------------------------------------------------------------------
// Task 1 starts by being called normally (see setup(), bottom of file).
// Tasks 2 and 3 have never run yet when the OS begins — so we hand-build
// a fake "already saved" stack frame for each of them here. It's shaped
// exactly like what portSAVE_CONTEXT() would have produced, so that the
// very first time the scheduler switches to Task2 or Task3, portRESTORE
// _CONTEXT() + reti jumps straight into that task's function as if it had
// been interrupted right at its very first instruction.
uint8_t *init_task_stack(uint8_t *stack_top, void (*task_func)(void)) {
    uint16_t addr = (uint16_t)task_func;
    *stack_top-- = (uint8_t)(addr & 0xFF);   // return address, low byte
    *stack_top-- = (uint8_t)(addr >> 8);      // return address, high byte
    *stack_top-- = 0x00;                      // dummy r0
    *stack_top-- = 0x80;                      // SREG with interrupts enabled
    *stack_top-- = 0x00;                      // dummy r1
    for (uint8_t r = 2; r <= 31; r++) {
        *stack_top-- = 0x00;                  // dummy r2..r31
    }
    return stack_top + 1;
}

// ---------------------------------------------------------------------------
// SECTION 4: THE SCHEDULER LOGIC (plain, easy-to-read C)
// ---------------------------------------------------------------------------

// Every tick, any task that's WAITING gets its counter decremented.
// Once it hits 0, that task becomes READY again.
void update_delays(void) {
    for (uint8_t i = 0; i < NUM_TASKS; i++) {
        if (tasks[i].state == WAITING) {
            if (tasks[i].delay_ticks > 0) tasks[i].delay_ticks--;
            if (tasks[i].delay_ticks == 0) tasks[i].state = READY;
        }
    }
}

// Simple round-robin: starting after the current task, find the next
// task that is READY and hand it the CPU.
void scheduler(void) {
    uint8_t next = current_task;
    for (uint8_t i = 0; i < NUM_TASKS; i++) {
        next = (next + 1) % NUM_TASKS;
        if (tasks[next].state == READY) {
            current_task = next;
            tasks[current_task].state = RUNNING;
            return;
        }
    }
    // If nothing is READY (all waiting/suspended), we just keep running
    // whatever was already selected — avoids the OS getting "stuck".
}

// Called BY a task, from inside its own function, to sleep for N ticks
// (N milliseconds, since our tick = 1ms). It marks itself WAITING and
// then just spins — but because it's marked WAITING, the scheduler will
// skip right over it and give other tasks the CPU. When update_delays()
// flips it back to READY, this loop simply exits and the task continues.
void os_delay(uint16_t ticks) {
    tasks[current_task].delay_ticks = ticks;
    tasks[current_task].state = WAITING;
    while (tasks[current_task].state == WAITING) {
        ; // do nothing — this is where the "frozen" time is spent
    }
}

// A minimal semaphore: wait until the Serial port is free, then take it.
// The cli()/sei() pair makes the "check, then take" step atomic so two
// tasks can never both believe they grabbed the lock at the same time.
void serial_take(void) {
    while (1) {
        cli();
        if (!serial_lock) { serial_lock = 1; sei(); return; }
        sei();
    }
}
void serial_give(void) {
    serial_lock = 0;
}

// ---------------------------------------------------------------------------
// SECTION 5: THE TIMER1 INTERRUPT — THIS *IS* THE OPERATING SYSTEM
// ---------------------------------------------------------------------------
// ISR_NAKED tells the compiler: "don't add your own entry/exit code, I'm
// handling absolutely everything myself." That's required because a normal
// ISR only saves the few registers IT happens to use — we need to save
// ALL 32, for the task that got interrupted, not for the ISR itself.
ISR(TIMER1_COMPA_vect, ISR_NAKED) {
    portSAVE_CONTEXT();

    // Remember exactly where this task's "stack top" ended up.
    tasks[current_task].sp = (uint8_t *)SP;

    // It was RUNNING a moment ago; now it's merely READY again (unless it
    // had already marked itself WAITING/SUSPENDED before this interrupt).
    if (tasks[current_task].state == RUNNING) {
        tasks[current_task].state = READY;
    }

    tick_count++;

    // --- poll the two push buttons (rising-edge triggered) ---
    uint8_t btn1 = (PIND & (1 << PD5)) ? 1 : 0;
    uint8_t btn2 = (PIND & (1 << PD6)) ? 1 : 0;
    if (btn1 && !btn1_prev) {
        tasks[0].state = SUSPENDED;               // Button 1: pause Task1
    }
    if (btn2 && !btn2_prev) {
        if (tasks[0].state == SUSPENDED) tasks[0].state = READY;  // Button 2: resume Task1
    }
    btn1_prev = btn1;
    btn2_prev = btn2;

    update_delays();
    scheduler();

    // Point the real CPU stack pointer at the NEXT task's saved stack.
    SP = (uint16_t)tasks[current_task].sp;

    portRESTORE_CONTEXT();
    asm volatile ("reti");
}

// ---------------------------------------------------------------------------
// SECTION 6: THE THREE TASKS
// ---------------------------------------------------------------------------
// Each is a normal-looking function with an infinite loop. Notice there's
// no scheduling logic here at all — the task doesn't know or care that
// it's being paused and resumed constantly. That's the whole point.

void task1(void) {
    for (;;) {
        PORTD ^= (1 << PD2);           // flip LED1
        serial_take();
        Serial.print(F("[Task1] tick="));
        Serial.println(tick_count);
        serial_give();
        os_delay(200);                 // sleep 200ms
    }
}

void task2(void) {
    for (;;) {
        PORTD ^= (1 << PD3);           // flip LED2
        serial_take();
        Serial.print(F("[Task2] tick="));
        Serial.println(tick_count);
        serial_give();
        os_delay(500);                 // sleep 500ms
    }
}

void task3(void) {
    for (;;) {
        PORTD ^= (1 << PD4);           // flip LED3
        serial_take();
        Serial.print(F("[Task3] tick="));
        Serial.println(tick_count);
        serial_give();
        os_delay(1000);                // sleep 1000ms
    }
}

// ---------------------------------------------------------------------------
// SECTION 7: BOOT-UP
// ---------------------------------------------------------------------------
void setup() {
    Serial.begin(9600);

    // Configure pins directly via registers (no pinMode/digitalWrite —
    // staying true to "bare metal, no abstraction layers").
    DDRD |= (1 << PD2) | (1 << PD3) | (1 << PD4);     // LED pins = outputs
    DDRD &= ~((1 << PD5) | (1 << PD6));                // button pins = inputs
    PORTD &= ~((1 << PD2) | (1 << PD3) | (1 << PD4));  // LEDs start off

    // Task 1 will be launched with a normal function call below, so it
    // simply inherits the main/system stack — no priming needed for it.
    tasks[0].state = RUNNING;
    tasks[0].delay_ticks = 0;

    // Tasks 2 and 3 have never run — pre-load their private stacks.
    tasks[1].state = READY;
    tasks[1].delay_ticks = 0;
    tasks[1].sp = init_task_stack(&task_stack[1][STACK_SIZE - 1], task2);

    tasks[2].state = READY;
    tasks[2].delay_ticks = 0;
    tasks[2].sp = init_task_stack(&task_stack[2][STACK_SIZE - 1], task3);

    current_task = 0;

    // --- Configure Timer1 for a 1ms tick (the OS "heartbeat") ---
    // 16,000,000 Hz / 64 prescaler / 1000 Hz desired = 250 counts.
    // CTC mode resets the timer automatically at OCR1A, so OCR1A = 249.
    cli();
    TCCR1A = 0;
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);  // CTC, prescaler 64
    OCR1A  = 249;
    TIMSK1 = (1 << OCIE1A);                              // enable compare-match interrupt
    TCNT1  = 0;
    sei();

    Serial.println(F("=== Bare-Metal RTOS booting ==="));
    Serial.println(F("Task1=LED@D2  Task2=LED@D3  Task3=LED@D4"));
    Serial.println(F("Button@D5=pause Task1   Button@D6=resume Task1"));

    task1();   // hand control to Task1 — it never returns.
}

void loop() {
    // Intentionally empty. All scheduling happens inside the Timer1
    // interrupt above; we never actually reach this function.
}
