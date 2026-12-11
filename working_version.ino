#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>

#define MAX_TASKS 3

#define LED1 8
#define LED2 9
#define LED3 10

#define BUTTON1 2
#define BUTTON2 3

typedef enum
{
    READY,
    RUNNING,
    WAITING,
    SUSPENDED
} task_state_t;

typedef struct
{
    void (*task)(void);
    volatile uint16_t delay;
    volatile task_state_t state;
} TCB;

volatile uint32_t systemTick = 0;
volatile uint8_t currentTask = 0;

TCB tasks[MAX_TASKS];
void timer1_init()
{
    cli();

    TCCR1A = 0;
    TCCR1B = 0;

    TCCR1B |= (1 << WGM12);

    OCR1A = 249;

    TCCR1B |= (1 << CS11) | (1 << CS10);

    TIMSK1 |= (1 << OCIE1A);

    sei();
}

ISR(TIMER1_COMPA_vect)
{
    systemTick++;

    for (uint8_t i = 0; i < MAX_TASKS; i++)
    {
        if (tasks[i].state == WAITING)
        {
            if (tasks[i].delay > 0)
            {
                tasks[i].delay--;

                if (tasks[i].delay == 0)
                {
                    tasks[i].state = READY;
                }
            }
        }
    }
}
