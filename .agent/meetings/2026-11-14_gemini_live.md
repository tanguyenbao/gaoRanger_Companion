# 2026-11-14 Gemini Live assistant

Attendees: user, Claude.

## Decisions
1. Gemini access mode = Live API over WebSocket (answers plan item 3). Docs read before coding; the model can be refreshed/chosen from the PC tool.
2. The API key lives in the board's NVS.
3. Streaming only from the wake word until goodbye. While streaming the wake-word engine is stopped (RAM); after the session ends it starts again.
4. A separate hub tool `gemini` configures the board over Wi-Fi: Gemini key, model (refresh list), microphone gain (range checked: ES8311 0..42 dB in 6 dB steps), speaker volume, test conversation.
5. Wake word heard -> LED flashes several colours while several notes play at the same time; goodbye -> other colours/notes; errors -> red blinks.
6. Gemini decides when the session ends (tool end_session after a goodbye); the board closes the WebSocket and re-arms the wake word.

## Open / assumed (not asked)
- Half duplex (microphone muted while the speaker plays) because there is no echo canceller.
- 30 s of silence from Gemini also ends the session; a goAway ends it too.
- No default model name in firmware.
- Config link is unencrypted on the LAN (ISS-008).
