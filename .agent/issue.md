# Issues

One entry per issue; update in place.

## ISS-001 Node sensor name mismatch [fixed 2026-11-12] (first seen 2026-11-12)
Help said `SHT41`, kit has SI7020 (I2C1 PB8/PB9). User confirmed SI7020 is correct; command 03 renamed `SI7020`.

## ISS-002 BLE Wi-Fi password sent in clear (open, first seen 2026-11-13)
Draft GATT (Tools/hub/core/ble_protocol.py) writes the Wi-Fi password as plain text. Needs a decision: LE Secure Connections pairing with encrypted characteristics, or an app-level key exchange. Not blocking the simulation.

## ISS-003 Hub tool pages not styled/checked on screen (open, first seen 2026-11-13)
Hub + tools `s31` and `home` were checked headless only (offscreen Qt, logic asserts). Layout on a real screen and real BLE/serial not seen yet.

## ISS-004 Windows firewall / network for the Wi-Fi link (open, first seen 2026-11-13)
The simulator listens on TCP 47600 and UDP 47601 on all PC adapters (several virtual adapters exist: 192.168.115.x, 192.168.152.x, 192.168.1.x). Windows Firewall may block inbound traffic on the first run; the S31 must be on the same LAN as the PC (192.168.1.x) and the router must not isolate Wi-Fi clients. Not tested with a real S31.
