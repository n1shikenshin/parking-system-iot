# Smart Parking System

PIN-controlled car park built on two boards, with a live web dashboard running in Docker.

**Course:** Embedded and IoT Systems, Universiti Teknologi PETRONAS (September 2026 semester)
**Instructor:** Dr. Patrick

## Team

| Name | Student ID |
|---|---|
| Muhammad Adam Danish Bin Nurulfuad | 22011752 |
| Wan Aiman Al Mujaheed Bin Wan Hishamuddin | 22011230 |

## What it does

A driver types a 4-digit PIN on the NUC140 keypad. The mbed checks the PIN, assigns a free slot, opens a parking record, and replies to the kiosk. Typing the same PIN again ends the stay and shows the fee. Two of the four slots are also watched by real analog sensors. Everything is sent over Ethernet to a Docker dashboard that shows the slots, events, revenue, and a rate that depends on live weather and public holidays.

## Architecture

```
Keypad -> NUC140 --UART--> mbed LPC1768 --Ethernet (HTTP POST)--> Docker API --> Web dashboard
                            ^ pots (ADC)                           ^ weather + holiday data
                            v Application Board LCD
```

| Part | Role |
|---|---|
| NUC140 (Nu-LB-NUC140) | Entrance kiosk: keypad, LCD, 7-segment, LEDs, buzzer, UART |
| mbed LPC1768 on the Application Board | Controller: PIN list, slots, fees, ADC sensors, LCD status, Ethernet |
| Laptop (Docker) | API, SQLite database, dashboard, weather and holiday pricing |

## Repository layout

```
parking-system/
├── nuc140/Smpl_7seg/        Keil project for the NUC140
├── lpc1768/<program>/       Mbed Studio program for the mbed
├── bridge/                  Python test tool (fake mode)
├── docker/                  Docker Compose, API, dashboard
└── docs/protocol.md         Message format
```

## Hardware

- Nu-LB-NUC140 learning board
- mbed LPC1768 on the mbed Application Board (LCD, two potentiometers, RJ45 jack)
- Ethernet cable from the mbed's jack straight to the laptop
- 3 jumper wires between the boards
- Laptop with Docker Desktop, Keil uVision, and Mbed Studio

### Wiring between the boards (UART, 9600 baud, 8N1)

| NUC140 | mbed LPC1768 |
|---|---|
| GPB1 (TX0, chip pin 33) | p10 (RX) |
| GPB0 (RX0, chip pin 32) | p9 (TX) |
| GND | GND |

Each board is powered by its own USB cable. TX goes to RX, so the signal wires cross.

### Network (direct cable, fixed addresses)

| Device | Address |
|---|---|
| Laptop Ethernet adapter | 192.168.50.1, mask 255.255.255.0, no gateway |
| mbed | 192.168.50.2 (set in `main.cpp`) |

Leave the gateway empty so the laptop's internet stays on Wi-Fi, which the weather and holiday data need. Allow inbound TCP port 8000 in the Windows firewall:

```
New-NetFirewallRule -DisplayName "Parking API" -Direction Inbound -Protocol TCP -LocalPort 8000 -Action Allow
```

## How to run

1. **Laptop network:** set the Ethernet adapter to the fixed address above.
2. **Docker:**
   ```
   cd docker
   docker compose up --build
   ```
   Dashboard: http://localhost:8000  (API docs: http://localhost:8000/docs)
   For a clean start, stop it and delete `docker/data/parking.db` first.
3. **NUC140:** open `nuc140/Smpl_7seg/Keil/proj_7seg.uvprojx` in Keil, build (F7), load (F8).
4. **mbed:** open the program in Mbed Studio and build. Copy the new `.bin` to the MBED drive (delete older `.bin` files first), then unplug and replug the mbed.
   The program folder must contain `C12832A1Z.h`, `C12832A1Z.cpp`, and `Small_7.h` for the LCD.
5. **Power order:** start Docker first, then power the mbed with both knobs turned fully down.

### mbed LEDs

| LED | Meaning |
|---|---|
| LED1 | On = Ethernet connected |
| LED2 | Toggles when a PIN arrives from the NUC140 |
| LED3 | Toggles when the mbed sends a reply to the NUC140 |
| LED4 | On = the last message to the PC was accepted |

## Using the system

- Valid PINs (digits 1 to 8 only, because the keypad has keys 1 to 9): `1234`, `2345`, `3456`, `4567`
- Key 9 clears the PIN. The PIN is accepted after the 4th digit. An idle PIN entry clears after 10 seconds.
- The same PIN enters and exits. The mbed decides which one it is.
- Demo timing: 1 real second counts as 1 parking minute, at RM 0.50 per minute.
- Three wrong PINs in a row start the alarm: "ALARM!" on the LCD, an LED chase on LED1 to LED4, and a beeping buzzer for 3 seconds. The dashboard shows an alarm row and a red banner.
- The 7-segment on the NUC140 shows the number of free slots.

### Slots and sensors

| Slot | How it becomes taken |
|---|---|
| 1 | Knob 1 (ADC on p19), or a PIN |
| 2 | Knob 2 (ADC on p20), or a PIN |
| 3, 4 | A PIN only (simulated) |

A knob above 60% means a car is present, and below 40% means it has gone. Two levels stop the reading flickering. PINs fill slot 4 first, then 3, so the knob slots stay free for the sensors.

### Application Board LCD

Shows the free count, network status, a box per slot (filled = taken), and the last event.

## Dashboard and external data

- Slot map, event log, free-slot count, revenue, entries, exits, alarms, and entries by hour of day
- Live weather for Ipoh from Open-Meteo, with a 20% rain discount on the rate
- Malaysian public holidays from the Python `holidays` library, with free parking on a holiday
- To test a holiday: `/pricing?date=2026-12-25`

### API endpoints

| Endpoint | Purpose |
|---|---|
| `GET /health` | Check the API is running |
| `POST /event`, `POST /slot` | Receive events and slot changes from the mbed |
| `GET /events`, `GET /slots` | Latest events and slot states |
| `GET /stats` | Revenue, counts, entries by hour |
| `GET /weather`, `GET /holiday`, `GET /pricing` | External data and the current rate |

## Message protocol

NUC140 and mbed talk in text lines ending with a newline. See `docs/protocol.md`. The mbed turns each line meant for the PC into an HTTP POST.

| Direction | Messages |
|---|---|
| NUC140 to mbed | `PIN,<pin>`, `ALARM` |
| mbed to NUC140 | `OK,<slot>`, `DENIED`, `FULL`, `FEE,<amount>`, `FREE,<count>` |
| mbed to PC | `SLOT,<n>,<OCC or FREE>`, `EVT,ENTRY,...`, `EVT,EXIT,...`, `EVT,ALARM` |

## How it meets the project specification

| Requirement | Where |
|---|---|
| GPIO as switch input | NUC140 keypad |
| 7-segment or LCD | NUC140 LCD and 7-segment, Application Board LCD |
| Timer | Keypad debounce and timeouts, parking duration on the mbed |
| ADC (multiple) | Two potentiometers as slot sensors |
| UART, Ethernet | UART between the boards, Ethernet to the PC |
| Both boards communicating | Kiosk and controller cooperate on every PIN |
| Data from elsewhere | Live weather and public holidays |
| Docker, graphical output | API, database, and web dashboard in Docker |
| RTOS | Partly: a network thread and a mutex-protected message queue (the main logic is one loop) |

## Limitations

- Only slots 1 and 2 have real sensors, because the board has two potentiometers. Slots 3 and 4 are simulated.
- The weather and holiday rate is shown on the dashboard only. The mbed charges a fixed rate.
- The PIN list is hard-coded on the mbed.
- Events are lost if the network drops, because the mbed doesn't store and resend them.
- Holidays tied to the lunar calendar are calculated and can differ by a day from the official date. State holidays are not included.
- There is no servo gate.

## Troubleshooting

| What you see | Likely cause |
|---|---|
| NUC140 says "No reply" | Wires between the boards, or the mbed isn't running the parking program |
| LED1 never turns on | Ethernet cable not connected, or the mbed's static address settings are wrong |
| LED1 on, LED4 off | The mbed can't reach the API: check Docker, the laptop address, and the firewall rule |
| Dashboard doesn't change | Press Ctrl+F5, and check that Docker is running |
| Slot starts red at power-up | That knob was left on the "car present" side |
| `ping 192.168.50.2` fails | The laptop Ethernet adapter isn't set to 192.168.50.1 |

## Demo checklist

- [ ] Laptop Ethernet set to 192.168.50.1, and `ipconfig` confirms it
- [ ] Firewall rule for port 8000 in place
- [ ] Delete `docker/data/parking.db`, then start Docker and open the dashboard
- [ ] Both knobs fully down, then power up the mbed
- [ ] LED1 then LED4 turn on, and the dashboard shows 4 free slots
- [ ] Type `1234`: slot 4 turns red. Type it again: the fee shows and the slot frees
- [ ] Turn knob 1 up: slot 1 turns red and the free count drops
- [ ] Fill the car park, then try one more PIN: "Car park full"
- [ ] Type a wrong PIN three times: the alarm effect and the dashboard banner#   p a r k i n g - s y s t e m - i o t  
 