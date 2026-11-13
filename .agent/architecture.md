# Architecture (draft)

```mermaid
flowchart LR
  U[User voice/console] --> C
  AI[Gemini over WiFi] <--> C[Center: ESP32-S31 Function CoreBoard, later Rasp]
  PC[PC app PySide6: BLE config + smart-home sim] <-- BLE --> C
  C -- "v1 UART (later USB CDC), hex frames" --> N1[Node ID01: STM32F401RE]
  N1 -. "help = codebook" .-> C
```

## Codebook rule
Node `help` lines: `<NAME> <ARGS>`. Command id = 0-based line index; for `A/B/C` argument groups the choice id = index; free text is raw bytes.
v1: 00 LED RED/GREEN/BLUE ON/OFF/TOGGLE, 01 TEXT <STRING>, 02 BUZZER ON/OFF, 03 SI7020, 04 LIGHT.
`00 00 02` = LED RED TOGGLE; `02 00` = BUZZER ON.

## Frame (approved, MVP)
`SOF(0xA5) | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16`; CRC-16/CCITT-FALSE over LEN..PAYLOAD. HELLO{id,proto,fw,help_hash,node_nonce} -> HELLO_ACK{center_nonce}; Center caches help by hash; PING keepalive. No MAC/crypto in v1. Node ID fixed in firmware (ID01).

Layers (global rule): entrypoint -> features -> services/logic -> drivers/HAL -> platform. Transport (UART) isolated so it can change.
Open points: see meetings/2026-11-12_kickoff.md.
