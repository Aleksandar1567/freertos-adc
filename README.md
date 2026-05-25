# FreeRTOS ADC Monitor – MSP430F5529

A FreeRTOS-based embedded application for the **MSP430F5529 LaunchPad** that continuously samples two ADC channels, computes a moving average, compares readings against a configurable threshold, and reports LED state over UART.

---

## Overview

The firmware reads two analog inputs (channels 0 and 1) every 1500 ms, averages the last four samples per channel, and drives two LEDs (LD3 and LD4) based on whether each channel's average exceeds a threshold value. The threshold can be updated at runtime either via physical buttons or by sending a two-byte value over UART.

---

## Architecture

The application uses three tasks, one software timer, and four FreeRTOS queues/mailboxes.

```
ADC ISR ──► xADCQueue ──► xTask1 ──► xSendMailbox0 ──► xTask2 ──► UART + LEDs
                                  └──► xSendMailbox1 ──►    ▲
UART ISR ──────────────────────────────► xQueueT2 ──────────┘
PORT1 ISR ──► xTask3 ──────────────────► xQueueT2
```

### Tasks

| Task | Priority | Responsibility |
|------|----------|----------------|
| `xTask1` | 2 | Receives raw ADC samples, maintains a 4-sample sliding window, and computes the moving average for each channel. Sends averages to the mailboxes. |
| `xTask2` | 3 | Reads averaged values from both mailboxes, compares against `max_value`, toggles LD3/LD4, and transmits status strings over UART. Also consumes threshold updates from `xQueueT2`. |
| `xTask3` | 2 | Debounces button presses (S3 / S4) and forwards button identifiers to `xQueueT2`. |

### Software Timer

`xADCTimer` fires every **1500 ms** and triggers an ADC conversion sequence by setting `ADC12SC`.

### Queues & Mailboxes

| Handle | Length | Item type | Purpose |
|--------|--------|-----------|---------|
| `xADCQueue` | 2 | `ADCMessage` | Raw ADC samples from ISR → `xTask1` |
| `xSendMailbox0` | 1 | `uint16_t` | Channel 0 average → `xTask2` |
| `xSendMailbox1` | 1 | `uint16_t` | Channel 1 average → `xTask2` |
| `xQueueT2` | 5 | `uint16_t` | Button events and UART threshold → `xTask2` |

---

## Hardware

- **Target board:** Texas Instruments MSP430F5529 LaunchPad
- **ADC inputs:** P6.0 (channel 0), P6.1 (channel 1)
- **Buttons:** S3 on P1.4, S4 on P1.5 (active-low, pull-up enabled)
- **LEDs:** LD3, LD4 (controlled via HAL)
- **UART:** USCI_A1 on P4.4 (TX) / P4.5 (RX), 9600 baud, 1 MHz SMCLK

---

## Threshold Control

The comparison threshold (`max_value` in `xTask2`) can be changed three ways:

- **Button S3 (P1.4):** increments threshold by 1
- **Button S4 (P1.5):** decrements threshold by 1
- **UART RX:** send a 2-byte packet; the firmware computes `100 × byte[0] + byte[1]` and sets the threshold directly (masked to 12 bits)

---

## UART Output

Whenever `xTask2` evaluates a channel, it transmits one of the following strings at 9600 baud:

```
Diode LD3 ON
Diode LD3 OFF
Diode LD4 ON
Diode LD4 OFF
```

---

## ADC Configuration

| Parameter | Value |
|-----------|-------|
| Resolution | 12-bit (`ADC12RES_2`) |
| Sequence mode | Two channels (`ADC12CONSEQ_1`) |
| Sample trigger | Software timer → `ADC12SC` |
| Clock source | `ADC12SSEL_0` (internal ADC12 oscillator) |
| Conversion period | 1500 ms |

---

## Project Structure

```
.
├── main.c                  # Application entry point, tasks, ISRs
├── FreeRTOSConfig.h        # FreeRTOS configuration
└── ETF5529_HAL/
    └── hal_ETF_5529.h      # Board HAL (LEDs, clock setup)
```

---

## Dependencies

- [FreeRTOS](https://www.freertos.org/) (tasks, queues, timers, notifications)
- Texas Instruments MSP430 DriverLib / driverlib headers (`msp430.h`)
- ETF5529 HAL (`hal_ETF_5529.h`)

---

## Build & Flash

This project is intended to be built with **Code Composer Studio (CCS)** targeting the MSP430F5529.

1. Import the project into CCS (`File → Import → CCS Project`).
2. Build (`Ctrl+B`).
3. Flash via the on-board eZ-FET debug probe (`Run → Debug`).

---

## Author

**Aleksandar Petos** (0454/2019) — May 2023  
Project #48
