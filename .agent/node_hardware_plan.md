# Node Hardware plan

Scope: Node/Hardware only. Cross-board design goes in architecture.md. Decisions pending the user are marked "proposed, pending user".

## Goals
- Nucleo-F401RE (STM32F401RE) with RGB LED, light sensor, SI7020, buzzer, UART + IRQ to Center. Schematic docs to be supplied by user (-> .doc).


## Steps
| # | Step | Status | Notes |
|---|---|---|---|
| 1 | Receive schematic/docs | planned | needs user |
| 2 | Pin map for UART/IRQ/I2C/LED/buzzer | planned | |

## Proposed, pending user
(none yet)

## Pin map from kit code (2026-11-12)
LED1 R PB13 / G PA11 / B PA10; LED2 R PA1 / G PA0 / B PC8; buzzer PC9; SI7020 I2C1 PB8/PB9; light ADC1_IN15 PC5; LCD SPI1 (PA5, PA7, PB6, PC7, PA9, PB10, PA8); debug USART2 PA2/PA3 (ST-LINK VCP).
Link: USART6 TX=PC6, RX=PA12 (IRQ dropped from v1) (checked against buttons B1 PB5, B2 PB3, B3 PA4, B4 PB0, B5 PB4: no conflict). LCD dropped, its pins are free.

## Link pins (decided 2026-11-12, user may revise)
USART6 AF8: TX=PC6, RX=PA12. IRQ out = PC10. LCD pins untouched. Verify header access and that kit buttons do not use these pins.
