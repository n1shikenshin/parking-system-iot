# Smart Parking System

PIN-controlled car park using two boards and a Docker dashboard.

- **NUC140 (Nu-LB-NUC140):** entrance kiosk. Keypad, LCD, 7-segment, UART.
- **mbed LPC1768:** controller. PIN list, slot logic, fees, UART to the NUC140, USB serial to the PC.
- **PC (Docker):** API, SQLite database, web dashboard, live weather and holiday pricing.

## Architecture

```
Keypad -> NUC140 --UART--> mbed LPC1768 --USB serial--> Python bridge --HTTP--> Docker API --> Dashboard
```

## Wiring (NUC140 <-> mbed)

| NUC140 | mbed LPC1768 |
|---|---|
| GPB1 (TX0, chip pin 33) | p10 (RX) |
| GPB0 (RX0, chip pin 32) | p9 (TX) |
| GND | GND |

9600 baud, 8N1. Each board is powered by its own USB cable.

## How to run

1. **NUC140:** open `nuc140/Smpl_7seg/Keil/proj_7seg.uvprojx` in Keil, build (F7), load (F8).
2. **mbed:** open `lpc1768/parking_controller` in Mbed Studio, build, copy the `.bin` to the MBED drive, power cycle.
3. **Docker:**
   ```
   cd docker
   docker compose up --build
   ```
   Dashboard: http://localhost:8000  (API docs: http://localhost:8000/docs)
4. **Bridge** (needs the mbed's COM port):
   ```
   cd bridge
   venv\Scripts\activate
   python bridge.py COM5
   ```
   Without the mbed connected, use `python bridge.py fake` and type protocol lines by hand.

## Using the kiosk

- Valid PINs (digits 1 to 8 only): `1234`, `2345`, `3456`, `4567`
- Key 9 clears the entry. The PIN is accepted after the 4th digit.
- The same PIN enters and exits. The mbed decides which one it is.
- 3 wrong PINs in a row raises an alarm.
- Demo timing: 1 real second counts as 1 parking minute, RM 0.50 per minute.

## Dashboard and external data

- Slot map, event log, free-slot count
- Revenue, entries, exits, alarms, entries by hour of day
- Live weather for Ipoh (Open-Meteo) with a 20% rain discount
- Malaysian public holidays (Python `holidays` library): parking is free on holidays
- Test a holiday: `/pricing?date=2026-12-25`

## Protocol

See `docs/protocol.md`.

## Current limitations

- Slot occupancy is **simulated in software** from PIN entries. Real slot sensors (ADC) and the servo gate are not built.
- The weather and holiday rate is **shown on the dashboard only**. The mbed charges a fixed rate.
- The PIN list is hard-coded on the mbed.
- Lunar-calendar holidays are calculated and may differ by a day from official dates. State holidays are not included.
- The mbed to PC USB serial link has not been tested on real hardware, because the development PC did not create a serial port for the mbed.