# Meeting 2026-11-12 - Handshake + security

## Context
Link v1 = UART (Center UART1 GPIO17/18, Node USART6 PC6/PA12, IRQ PC10->GPIO21), USB CDC later. User has their own handshake scheme (to be presented); may include CRC + some security.

## Threats considered (agent)
1. Corruption on the wire -> CRC + SEQ.
2. Wrong/unknown/swapped Node -> handshake with ID, protocol version, help hash.
3. Spoof/replay by something attached to the bus -> optional challenge-response + per-frame MAC + counter (low risk for v1, board-to-board).
4. AI misuse (Gemini prompt injection or a wrong command driving an actuator) -> the practical risk: Center-side allowlist, per-command "needs confirmation" flag. Not a link-level feature.
5. Eavesdropping -> encryption judged unnecessary on a board-to-board wire.

## Proposed by agent (pending user)
- Frame: `SOF | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16` (CRC-16/CCITT-FALSE over LEN..PAYLOAD). FLAGS reserves a bit for a later MAC.
- Handshake: Node->Center `HELLO{id, proto, fw, help_hash, node_nonce}`; Center->Node `HELLO_ACK{center_nonce}`; Center fetches help in chunks if hash unknown, caches by hash; then PING/keepalive; timeout -> Node returns to HELLO.
- Optional auth (v2): pre-shared key, `MAC = HMAC-SHA256(key, node_nonce || center_nonce || frame)` truncated to 4-8 bytes + monotonic counter. Key never in repo; STM32 key in protected flash (RDP), ESP32 key in encrypted NVS.
- v1 ID: fixed constant in Node firmware (ID01).

## User scheme
(to be recorded)

## Open
- User's handshake scheme.
- Who/what are we defending against; is MAC overhead (4-8 bytes/frame) acceptable.
- CRC variant, key provisioning, ID assignment (fixed vs strap vs ID EEPROM like Rasp HAT).

## Decided (user, same day)
- All agent proposals above approved (frame, HELLO handshake, v1 fixed ID); the earlier kickoff "Proposed" items (UART v1, HELLO/hash handshake, hex frame, int16 sensor replies, append-only help, "/" separator, parse-help exception) are approved too.
- Scope: MVP only. v1 defends against wire noise: CRC16 + SEQ + HELLO handshake. NO MAC/authentication/crypto in v1 (the v2 section stays as a future option).
- Node ID: constant in firmware (ID01).
- Frame: `SOF(0xA5) | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16`. SOF = start-of-frame marker for resync (default 0xA5 unless user objects). LEN = bytes of ID+FLAGS+SEQ+PAYLOAD. CRC-16/CCITT-FALSE over LEN..PAYLOAD. FLAGS = response / error / more-chunks bits (details at design time). No byte stuffing (LEN + CRC resync).
- Remaining design details (max payload size, timeouts, help chunk size) go into the plans when coding starts.

## Scope change (user)
IRQ line is OUT of v1 (no PC10 / GPIO21). Link = UART TX/RX + GND only. Node->Center unsolicited data goes as normal frames; Center polls/listens. IRQ may return in a later version.
