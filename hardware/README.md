# Hardware

ESP32-S3-DevKitC-1 (clone; v1.0 or v1.1, may have octal PSRAM, so GPIO35–37 are never used). 12 V battery → TRACO TSR 1-2450 → 5 V.

| GPIO | Use | Stage | Notes |
|---|---|---|---|
| 12 | Blower PWM | 1 | NPN (2N2925, 1k base, 10k base pull-down) pulls the control wire low. **Inverted**: high = slower. 25 kHz, 10-bit. Wire high/open = full speed (fail-safe). |
| 13 | Blower tach | 1 | Open collector, 2 pulses/rev, internal pull-up, 1 ms glitch filter |
| 10 | Battery voltage | 1 | ADC1. 100k from +12 V, 22k to GND: Vbat = mV × 122 / 22 |
| 9 | (wired to GPIO10) | 1 | Input, no pulls, never driven |
| 2 | Ring button | 2 | Input with pull-down, high when pressed. GPIO39 must be high first |
| 39 | Ring light common anode | 2 | Held high |
| 42 / 41 / 40 | Ring light R / G / B cathodes | 2 | Low = lit |
| 47 / 48 | I²C SDA / SCL | 3, 5 | OLED 0x3D (0x3C with jumper), SDP810 0x25. GPIO48 also drives the RGB LED on v1.0 DevKits |
| 21 | Buzzer (optional) | 4 | 2N2925 switching a 12 V buzzer, high = sounding. Only the real firmware sounds it; test firmware holds it low. The buzzer sounding with the ESP32 out of its socket is intended (a dead-controller alarm): 100k from 12 V to the transistor's base turns it on unless GPIO21 holds it low. Don't add a pull-down; it may also chirp for a moment at power-on, reset or while flashing. Without a buzzer alarms show on the ring light and in the app |

Blower: San Ace 9BMB12P2K01, 12 V, 3.4 A max. Plug: red +12 V, black GND, yellow tach, brown PWM.
Pressure sensor (stage 5): Sensirion SDP810-500Pa across the venturi in the blower adapter; Q = K·√Δp.
