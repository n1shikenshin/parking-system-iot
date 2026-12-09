# Smart Parking System

A PIN-controlled smart parking system developed using two microcontroller boards, featuring real-time parking management and a web-based dashboard hosted in Docker.

**Course:** Embedded and IoT Systems  
**University:** Universiti Teknologi PETRONAS (September 2026 Semester)  
**Instructor:** Dr. Patrick

## Team Members

| Name | Student ID |
|---|---|
| Muhammad Adam Danish Bin Nurulfuad | 22011752 |
| Wan Aiman Al Mujaheed Bin Wan Hishamuddin | 22011230 |

## 1. Project Overview

The Smart Parking System is an embedded parking management solution that combines two microcontroller boards, analog sensors, Ethernet communication, and a web-based monitoring dashboard.

Drivers enter a 4-digit PIN using the keypad connected to the NUC140 board. The mbed LPC1768 processes the PIN, assigns an available parking slot, records the parking session, and sends a response back to the entrance kiosk.

When the same PIN is entered again, the system recognises it as an exit request, calculates the parking fee, and releases the occupied slot.

The system also uses two analog potentiometers as parking sensors to detect vehicle occupancy. Parking information and events are transmitted through Ethernet to a Docker-hosted API and web dashboard.

The dashboard provides real-time parking status, event logs, revenue statistics, and dynamic parking rates based on live weather conditions and Malaysian public holidays.

## 2. System Architecture

```text
Keypad
   |
   v
NUC140 Board
   |
   | UART Communication
   v
mbed LPC1768
   |
   | Ethernet (HTTP POST)
   v
Docker API
   |
   v
Web Dashboard

mbed LPC1768:
- Analog Potentiometers (ADC)
- Application Board LCD

Docker API:
- SQLite Database
- Weather Information
- Public Holiday Information
- Parking Rate Calculation
```

### System Components

| Component | Function |
|---|---|
| NUC140 (Nu-LB-NUC140) | Entrance kiosk responsible for keypad input, LCD display, 7-segment display, LEDs, buzzer, and UART communication. |
| mbed LPC1768 with Application Board | Main controller responsible for PIN validation, parking slot allocation, fee calculation, analog sensor readings, LCD status, and Ethernet communication. |
| Laptop (Docker) | Hosts the API, SQLite database, web dashboard, and external weather and public holiday integrations. |

## 3. Repository Structure

```text
parking-system/
├── nuc140/
│   └── Smpl_7seg/           # Keil project for NUC140
├── lpc1768/
│   └── <program>/           # Mbed Studio project
├── bridge/                  # Python testing tool (fake mode)
├── docker/                  # Docker Compose, API, and dashboard
└── docs/
    └── protocol.md           # Communication protocol documentation
```

## 4. Hardware Requirements

### Hardware Components

- Nu-LB-NUC140 Learning Board
- mbed LPC1768 with mbed Application Board
- Application Board LCD
- Two analog potentiometers
- Ethernet cable
- Three jumper wires for UART communication
- Laptop or PC

### Software Requirements

- Keil µVision
- Mbed Studio
- Docker Desktop
- Python (for the bridge testing tool)
- Web browser

### 4.1 UART Connections

The NUC140 communicates with the mbed LPC1768 using UART at **9600 baud, 8 data bits, no parity, and 1 stop bit (8N1)**.

| NUC140 | mbed LPC1768 |
|---|---|
| GPB1 (TX0, chip pin 33) | p10 (RX) |
| GPB0 (RX0, chip pin 32) | p9 (TX) |
| GND | GND |

**Important:** TX must connect to RX, and RX must connect to TX. Both boards are powered independently through their respective USB connections.

### 4.2 Ethernet Configuration

The system uses a direct Ethernet connection between the mbed LPC1768 and the laptop with static IP addresses.

| Device | IP Address | Subnet Mask |
|---|---|---|
| Laptop Ethernet Adapter | 192.168.50.1 | 255.255.255.0 |
| mbed LPC1768 | 192.168.50.2 | 255.255.255.0 |

The default gateway on the laptop Ethernet adapter should be left empty. This allows the laptop to maintain its internet connection through Wi-Fi for external weather and public holiday data.

**Windows Firewall Configuration**

Allow inbound TCP traffic on port 8000 so the mbed can communicate with the Docker API.

Run the following command in PowerShell as Administrator:

```powershell
New-NetFirewallRule -DisplayName "Parking API" -Direction Inbound -Protocol TCP -LocalPort 8000 -Action Allow
```

## 5. Installation and Setup

Follow these steps to build and run the Smart Parking System.

### Step 1: Configure the Laptop Network

Configure the laptop's Ethernet adapter with the following settings:

- IP Address: `192.168.50.1`
- Subnet Mask: `255.255.255.0`
- Default Gateway: Leave empty

Ensure that the Ethernet cable is connected directly between the laptop and the mbed LPC1768.

### Step 2: Start the Docker Services

Open a terminal and navigate to the Docker directory:

```bash
cd docker
docker compose up --build
```

Once the services have started, access the following URLs:

| Service | URL |
|---|---|
| Web Dashboard | http://localhost:8000 |
| API Documentation | http://localhost:8000/docs |

**Resetting the Database**

To start with a fresh database, stop the Docker services and delete:

```text
docker/data/parking.db
```

Then restart Docker.

### Step 3: Program the NUC140 Board

1. Open Keil µVision.
2. Load `nuc140/Smpl_7seg/Keil/proj_7seg.uvprojx`.
3. Build the project by pressing `F7`.
4. Download the program to the NUC140 board using `F8`.

### Step 4: Program the mbed LPC1768

1. Open the mbed project in Mbed Studio.
2. Build the program.
3. Copy the generated `.bin` file to the MBED drive.
4. Remove older `.bin` files before copying the new firmware.
5. Unplug and reconnect the mbed board.

**LCD Library Requirements**

Ensure the following LCD library files are included in the program folder:

- `C12832A1Z.h`
- `C12832A1Z.cpp`
- `Small_7.h`

### Step 5: Power On the System

1. Start Docker before powering on the mbed.
2. Ensure both potentiometers are turned fully down.
3. Power on the mbed LPC1768.
4. Check the mbed LEDs to confirm Ethernet and API connectivity.
5. Power on the NUC140 board.

## 6. mbed LED Indicators

| LED | Function |
|---|---|
| LED1 | ON indicates an Ethernet connection is established. |
| LED2 | Toggles whenever a PIN is received from the NUC140. |
| LED3 | Toggles whenever the mbed sends a response to the NUC140. |
| LED4 | ON indicates the latest message sent to the PC was accepted. |

## 7. System Operation

### 7.1 PIN Authentication

The system uses predefined 4-digit PINs for parking access.

**Valid PINs:**

- `1234`
- `2345`
- `3456`
- `4567`

The following rules apply:

- Only digits 1 to 8 are used for PIN entry.
- Pressing key 9 clears the current PIN.
- The PIN is automatically submitted after the fourth digit.
- An incomplete PIN is cleared after 10 seconds of inactivity.
- Entering the same PIN again registers an exit request.

### 7.2 Parking Fee Calculation

The demonstration uses accelerated parking time:

- 1 real second = 1 parking minute.
- Standard parking rate = RM0.50 per minute.

The parking fee is calculated based on the duration of the parking session.

### 7.3 Security and Alarm System

After three consecutive incorrect PIN attempts, the alarm system is activated.

The alarm includes:

- An "ALARM!" message displayed on the LCD.
- LED chasing animation from LED1 to LED4.
- A buzzer that sounds for 3 seconds.
- An alarm event recorded on the web dashboard.
- A red alarm notification banner on the dashboard.

### 7.4 Parking Availability Display

The NUC140 7-segment display shows the current number of available parking slots.

## 8. Parking Slots and Analog Sensors

The system supports four parking slots, with two slots monitored using analog potentiometers.

| Parking Slot | Detection Method |
|---|---|
| Slot 1 | Potentiometer 1 (ADC on p19) or PIN allocation |
| Slot 2 | Potentiometer 2 (ADC on p20) or PIN allocation |
| Slot 3 | PIN allocation (simulated) |
| Slot 4 | PIN allocation (simulated) |

### Sensor Thresholds

The potentiometers simulate vehicle detection using analog-to-digital conversion (ADC).

| Sensor Reading | System Response |
|---|---|
| Above 60% | Vehicle detected; slot occupied. |
| Below 40% | Vehicle departed; slot becomes available. |
| Between 40% and 60% | Previous slot state is maintained. |

The two thresholds provide hysteresis to prevent unstable readings and unnecessary changes in parking status.

**PIN Allocation Priority**

When a driver enters a valid PIN, the system allocates parking slots in the following order:

1. Slot 4
2. Slot 3
3. Other available slots

This allocation priority helps preserve Slots 1 and 2 for analog sensor detection.

### Application Board LCD

The mbed Application Board LCD displays:

- Total number of available parking slots.
- Ethernet connection status.
- Individual parking slot status.
- Latest parking event.

## 9. Web Dashboard and External Data Integration

The web dashboard provides a graphical interface for monitoring and managing the parking system.

### Dashboard Features

- Real-time parking slot status.
- Parking event history.
- Available parking slot count.
- Total parking revenue.
- Number of vehicle entries and exits.
- Alarm event monitoring.
- Vehicle entries by hour of the day.
- Dynamic parking rate information.

### External Data Integration

**1. Live Weather Information**

Weather information for Ipoh is retrieved from the Open-Meteo API.

- Displays current temperature and weather conditions.
- A 20% discount is applied to the parking rate when it is raining.

**2. Malaysian Public Holiday Integration**

The Python `holidays` library is used to identify Malaysian public holidays.

- Parking is free during recognised public holidays.
- The pricing system checks the holiday status before applying the standard parking rate.

**Testing Holiday Pricing**

The following endpoint can be used to test a specific date:

```text
/pricing?date=2026-12-25
```

## 10. API Endpoints

The Docker-hosted API provides the following endpoints:

| Method | Endpoint | Description |
|---|---|---|
| GET | `/health` | Checks API availability and connectivity. |
| POST | `/event` | Receives parking events from the mbed. |
| POST | `/slot` | Receives parking slot status updates. |
| GET | `/events` | Retrieves recent parking events. |
| GET | `/slots` | Retrieves current parking slot states. |
| GET | `/stats` | Retrieves revenue, parking statistics, and hourly entry data. |
| GET | `/weather` | Retrieves current weather information. |
| GET | `/holiday` | Checks Malaysian public holiday information. |
| GET | `/pricing` | Retrieves the current parking rate. |

## 11. Communication Protocol

The NUC140 and mbed LPC1768 communicate using newline-terminated text messages over UART.

The mbed also forwards relevant parking events to the Docker API using HTTP POST requests.

Refer to [`docs/protocol.md`](docs/protocol.md) for the complete communication protocol documentation.

### Message Types

| Direction | Message | Description |
|---|---|---|
| NUC140 → mbed | `PIN,<pin>` | Sends a driver's PIN. |
| NUC140 → mbed | `ALARM` | Sends an alarm notification. |
| mbed → NUC140 | `OK,<slot>` | PIN accepted and slot assigned. |
| mbed → NUC140 | `DENIED` | PIN rejected. |
| mbed → NUC140 | `FULL` | No parking slots available. |
| mbed → NUC140 | `FEE,<amount>` | Sends the parking fee. |
| mbed → NUC140 | `FREE,<count>` | Sends the available parking slot count. |
| mbed → PC | `SLOT,<n>,<OCC or FREE>` | Sends a parking slot status update. |
| mbed → PC | `EVT,ENTRY,...` | Reports a vehicle entry. |
| mbed → PC | `EVT,EXIT,...` | Reports a vehicle exit. |
| mbed → PC | `EVT,ALARM` | Reports an alarm event. |

## 12. Project Specification Compliance

The following table summarises how the project implements the required embedded systems concepts.

| Requirement | Implementation |
|---|---|
| GPIO as switch input | NUC140 keypad input. |
| 7-segment or LCD display | NUC140 LCD and 7-segment display, plus mbed Application Board LCD. |
| Timer | Keypad debounce, PIN timeout, and parking duration calculation. |
| Multiple ADC inputs | Two potentiometers used as analog parking sensors. |
| UART communication | Communication between NUC140 and mbed LPC1768. |
| Ethernet communication | Communication between the mbed and Docker API. |
| Two-board communication | NUC140 kiosk and mbed controller cooperate during PIN authentication and parking operations. |
| External data integration | Live weather information and Malaysian public holiday data. |
| Docker and graphical interface | Docker-hosted API, SQLite database, and web dashboard. |
| RTOS | Partial implementation using a network thread and mutex-protected message queue, while the main application logic runs in a single loop. |

## 13. System Limitations

The current implementation has the following limitations:

1. **Limited Physical Sensors:** Only Slots 1 and 2 have analog sensors. Slots 3 and 4 are simulated through PIN-based allocation.
2. **Fixed mbed Parking Rate:** Weather-based discounts and public holiday pricing are displayed on the dashboard only. The mbed currently uses a fixed parking rate.
3. **Hard-coded PINs:** Driver PINs are predefined in the mbed firmware.
4. **No Offline Event Storage:** Events may be lost during network interruptions because the mbed does not store and resend failed transmissions.
5. **Public Holiday Accuracy:** Lunar-calendar holidays are calculated using the Python `holidays` library and may differ by one day from official announcements. State-specific holidays are not included.
6. **No Automatic Gate:** The system does not currently include a servo motor or automatic parking barrier.

## 14. Troubleshooting

| Problem | Possible Cause / Solution |
|---|---|
| NUC140 displays "No reply" | Check the UART connections and ensure the mbed parking program is running. |
| LED1 does not turn ON | Check the Ethernet cable and the mbed static IP configuration. |
| LED1 is ON but LED4 is OFF | Check Docker services, the laptop Ethernet IP address, API availability, and Windows Firewall settings. |
| Dashboard does not update | Refresh the browser using `Ctrl + F5` and ensure Docker is running. |
| Slot appears occupied after startup | Check whether the corresponding potentiometer is above the vehicle detection threshold. |
| `ping 192.168.50.2` fails | Verify that the laptop Ethernet adapter is configured as `192.168.50.1` with the correct subnet mask. |

## 15. Demonstration Checklist

Use this checklist before demonstrating the system.

- [ ] Configure the laptop Ethernet adapter to `192.168.50.1`.
- [ ] Verify the network configuration using `ipconfig`.
- [ ] Ensure the Windows Firewall rule for TCP port 8000 is configured.
- [ ] Delete `docker/data/parking.db` if a fresh database is required.
- [ ] Start Docker using `docker compose up --build`.
- [ ] Open the web dashboard at `http://localhost:8000`.
- [ ] Turn both potentiometers fully down.
- [ ] Power on the mbed LPC1768.
- [ ] Verify that LED1 and LED4 turn ON.
- [ ] Confirm that the dashboard displays four available parking slots.
- [ ] Enter PIN `1234` and verify that Slot 4 becomes occupied.
- [ ] Enter PIN `1234` again and verify that the parking fee is displayed and Slot 4 becomes available.
- [ ] Turn Potentiometer 1 up and verify that Slot 1 becomes occupied.
- [ ] Fill all available parking slots and enter another valid PIN to test the parking-full response.
- [ ] Enter an incorrect PIN three times to test the alarm system and dashboard notification.

---

**Developed as part of the Embedded and IoT Systems course at Universiti Teknologi PETRONAS.**