# Arduino-Based RTOS Microproject

A basic Real-Time Operating System (RTOS)-inspired task scheduling project using an Arduino-compatible AVR microcontroller.

## Overview

This project demonstrates timer-driven task scheduling using the Timer1 hardware interrupt. Three LED tasks operate independently with different timing intervals, illustrating the fundamentals of multitasking and periodic task execution in embedded systems.

## Features

- Timer1 configured in CTC mode.
- 1 ms system tick generation (assuming a 16 MHz clock).
- Three independent LED tasks.
- Task state management: READY, RUNNING, WAITING and SUSPENDED.
- Countdown-based task wake-up mechanism.
- Interrupt-driven timing.

## Hardware Requirements

- Arduino Uno (ATmega328P)
- 3 LEDs
- 3 current-limiting resistors
- Breadboard
- Jumper wires

## LED Configuration

| LED | Arduino Pin | Function |
|---|---|---|
| LED 1 | Digital 8 | Task 1 |
| LED 2 | Digital 9 | Task 2 |
| LED 3 | Digital 10 | Task 3 |

## Working Principle

Timer1 generates periodic interrupts at a 1 ms interval. The interrupt service routine updates the system tick and manages task delays.

When a waiting task's countdown reaches zero, its state changes to READY, allowing it to be considered for execution by the scheduler.

Each LED task demonstrates independent periodic behaviour through timer-based execution.

## Learning Outcomes

- AVR timer configuration and interrupt handling.
- Basics of embedded task scheduling.
- Task state management.
- Periodic execution in embedded systems.
- Hardware-level programming using AVR registers.

## Future Improvements

- Implement priority-based scheduling.
- Add task synchronization mechanisms.
- Introduce button-based task control.
- Explore context switching and stack management.

---

**Project Category:** Embedded Systems | Arduino | RTOS Concepts
