# Node Firmware plan

Scope: Node/Firmware only. Cross-board design goes in architecture.md. Decisions pending the user are marked "proposed, pending user".

## Goals
- STM32F401RE. UART link, serve help, commands 00 LED, 01 TEXT, 02 BUZZER, 03 SI7020, 04 LIGHT.


## Steps
| # | Step | Status | Notes |
|---|---|---|---|
| 1 | UART transport + HELLO/help | planned | |
| 2 | LED RGB | planned | |
| 3 | TEXT to UART | planned | |
| 4 | BUZZER | planned | |
| 5 | SI7020 (I2C) | planned | |
| 6 | LIGHT sensor | planned | |

## Proposed, pending user
(none yet)

## Reuse notes (2026-11-12)
Kit code = ST SPL + Lumi SDK; ASM3 serial RX queue + frame state machine is the base to adapt: change UART to USART6 (PC6/PC7), replace Lumi frame with our hex frame + CRC, add help serving. Existing ASM2 (SI7020) and ASM4 (ADC light) code in .doc/nucleo_f401re/ is reference only. Framework choice (SPL vs HAL) pending user.

## Framework (decided 2026-11-12)
STM32 HAL. Port from kit code: GPIO LED/buzzer, I2C1 SI7020, ADC1_IN15 light, USART6 link (RX interrupt + ring buffer + frame state machine), USART2 TEXT debug print. Lumi SDK is not used.

## OTA (decided 2026-11-12): LAST step
Implement after all MVP features work: custom bootloader (S0), metadata (S1), slot A/B/scratch = S5/S6/S7, relink app to 0x08020000, OTA system frames 0xF0-0xFF (not in help), confirm after HELLO_ACK. App budget <= 128K. See meetings/2026-11-12_ota.md.
