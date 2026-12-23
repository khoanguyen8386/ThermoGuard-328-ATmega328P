# ThermoGuard-328 — ATmega328P Bare-Metal Fan Controller & Simulation Manual

[![MCU](https://img.shields.io/badge/MCU-ATmega328P--PU%20%40%2016%20MHz-00979D?style=flat-square&logo=arduino)](https://www.microchip.com/en-us/product/ATmega328P)
[![Language](https://img.shields.io/badge/Firmware-Bare--Metal%20C%20%2F%20AVR--ASM-A8B9CC?style=flat-square&logo=c)](Group07_ATmega328P/Circuits/A03_ThermoGuard/Source/main.c)
[![SimulIDE](https://img.shields.io/badge/Simulation-SimulIDE%201.1.0-2E7D32?style=flat-square)](https://simulide.com/)
[![Tests](https://img.shields.io/badge/Verification-46%2F46%20SimulIDE%20%7C%2077%2F77%20simavr-brightgreen?style=flat-square)](#verification--test-results)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg?style=flat-square)](LICENSE)

> **Group 07 Final Project** — *EE083IU Micro-processing Systems*  
> International University, Vietnam National University – Ho Chi Minh City (VNU-HCM)  
> Instructor: **Dr. Nguyen Tan Nhu** · Semester I, 2026–2027

**ThermoGuard-328** is a temperature-adaptive DC fan controller built directly on bare-metal **ATmega328P** registers (no Arduino core). It combines an NTC thermistor, proportional PWM fan control, latched over-temperature alarm, non-volatile EEPROM event logging, real-time UART CSV telemetry, interactive serial commands, and hardware watchdog recovery.

The repository includes **8 complete, progressively designed ATmega328P circuits** (from basic GPIO/ASM to the full ThermoGuard-328 capstone), pre-built HEX firmware, SimulIDE schematics, automated `simavr` test harnesses, a full PDF simulation manual, presentation slides, and real hardware demonstration assets.

---

## Hardware Prototype & Demo

![ThermoGuard-328 Hardware Prototype](assets/hardware_prototype.jpg)

*Real prototype running `A03_ThermoGuard` on an ATmega328P/Arduino UNO Rev3 board: 16×2 HD44780 LCD displaying live temperature (`30.7°C`), setpoint (`28.1°C`), manual mode (`MAN`), PWM fan duty (`42%`), and alarm state (`ALRM`) alongside status LEDs, buzzer, MOSFET driver + flyback diode, cooling fan, and potentiometer.*

- **Soldered PCB Photos & Real Demo Video:** Place your final soldered circuit photos and demo video (or link) in [`media/`](media/README.md) and update the links below:
  - Demo Video: *(add your YouTube / GitHub video link here after uploading)*
  - Soldered Circuit Photos: *(e.g. `media/soldered_top.jpg`, `media/soldered_bottom.jpg`)*

---

## Key Features (`A03_ThermoGuard`)

| Feature | Implementation |
| --- | --- |
| **Temperature Sensing** | 10 kΩ NTC thermistor (B = 3455 K) divider on `ADC0`, 16-sample averaging (1 dummy + 16), Beta equation conversion to 0.1°C resolution |
| **Setpoint Control** | Potentiometer on `ADC1` mapped linearly across **20.0°C – 40.0°C** (frozen while in `MANUAL` mode) |
| **Adaptive PWM Fan** | Timer0 Fast PWM on `PD6` (`OC0A`) at **976.6 Hz** (`clk/64`), proportional band 30% → 100% over 10.0°C with **1.0°C hysteresis**; clean disconnect at 0% (no 1/256 spike) |
| **Fail-Safe Fault Handling** | Open (`ADC > 1013`) or shorted (`ADC < 10`) NTC triggers `FLT` state, alternating yellow/red LEDs + buzzer, and **100% fan override** |
| **Latched Alarm & ACK** | Over-temperature (`T ≥ setpoint + 5.0°C`) latches `ALRM`, drives fan to 100%, sounds buzzer; stays latched until **acknowledged** (`INT1` button or serial `a`) AND cooled below alarm threshold |
| **Dual Operating Modes** | `AUTO` ↔ `MANUAL` toggled via debounced `INT0` external interrupt (`PD2`) or serial `m`; in `MANUAL`, fan duty directly tracks the potentiometer (0–100%) |
| **Persistent EEPROM Log** | Register-level `EEAR`/`EEDR`/`EECR` driver storing magic byte (`0x47`), peak temperature `Tmax` (0.5°C wear-limiting step), and total alarm count |
| **Watchdog Recovery** | 1-second hardware WDT (`WDTO_1S`) with `MCUSR` reset-cause reporting (`POWER-ON`, `EXTERNAL`, `BROWN-OUT`, `WATCHDOG`) and live hang-test command (`h`) |
| **Display & Telemetry** | 4-bit HD44780 16×2 LCD updated at 2 Hz + `9600 8N1` USART0 CSV telemetry at 1 Hz and interactive single-character commands |

---

## System Architecture & Pinout

![ThermoGuard-328 Block Diagram](assets/fig_1_1_block.png)

### ATmega328P Pin Mapping (`A03_ThermoGuard`)

| MCU Pin | UNO Label | PDIP-28 | Function | Notes |
| --- | --- | --- | --- | --- |
| `PD0` | D0 | 2 | `RXD` | Serial terminal commands (`9600 8N1`) |
| `PD1` | D1 | 3 | `TXD` | Serial CSV telemetry & events |
| `PD2` | D2 | 4 | `MODE` button (`INT0`) | Active-low, internal pull-up, 200 ms debounce |
| `PD3` | D3 | 5 | `ACK` button (`INT1`) | Active-low, internal pull-up, 200 ms debounce |
| `PD4` | D4 | 6 | LCD `RS` | HD44780 4-bit mode |
| `PD6` | D6 | 12 | Fan PWM (`OC0A`) | 100 Ω gate resistor → N-MOSFET (10 kΩ pull-down) + flyback diode |
| `PD7` | D7 | 13 | LCD `E` | HD44780 enable strobe |
| `PB0` | D8 | 14 | Green LED | `NORM` status |
| `PB1` | D9 | 15 | Yellow LED | `WARN` status (above setpoint, cooling) |
| `PB2` | D10 | 16 | Red LED | `ALRM` (blinking) / `ACK` (steady) |
| `PB3` | D11 | 17 | Buzzer | Active alarm / fault alert |
| `PB5` | D13 | 19 | Heartbeat LED | 1 Hz toggle inside Timer1 CTC ISR |
| `PC0` | A0 | 23 | `ADC0` NTC divider | `+5V — 10kΩ — node — NTC(10k, B3455) — GND` |
| `PC1` | A1 | 24 | `ADC1` Setpoint pot | `20.0°C … 40.0°C` (or `0–100%` in `MANUAL`) |
| `PC2–PC5` | A2–A5 | 25–28 | LCD `D4–D7` | 4-bit data bus |

For detailed wiring, BOM, and soldering checks, see [`docs/HARDWARE.md`](docs/HARDWARE.md).  
For the control law, finite state machine, memory usage, and EEPROM layout, see [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

---

## Circuit Catalog (8 Verified Projects)

| ID | Circuit | Folder | SimulIDE Tests | `simavr` Checks |
| --- | --- | --- | :---: | :---: |
| `B01` | LED Output (C) | [`Circuits/B01_LED/`](Group07_ATmega328P/Circuits/B01_LED/) | 2/2 PASS | 2/2 PASS |
| `B02` | LED Output (AVR Assembly) | [`Circuits/B02_LED_ASM/`](Group07_ATmega328P/Circuits/B02_LED_ASM/) | 3/3 PASS | 2/2 PASS |
| `B03` | Debounced Button Input | [`Circuits/B03_Button/`](Group07_ATmega328P/Circuits/B03_Button/) | 5/5 PASS | 6/6 PASS |
| `B04` | Two-Digit 7-Segment Counter | [`Circuits/B04_7Segment/`](Group07_ATmega328P/Circuits/B04_7Segment/) | 8/8 PASS | 14/14 PASS |
| `B05` | LCD Clock with Timer1 | [`Circuits/B05_LCD_Timer/`](Group07_ATmega328P/Circuits/B05_LCD_Timer/) | 3/3 PASS | 4/4 PASS |
| `A01` | NTC Thermometer (ADC + USART) | [`Circuits/A01_Temperature/`](Group07_ATmega328P/Circuits/A01_Temperature/) | 6/6 PASS | 12/12 PASS |
| `A02` | PWM Fan Speed Control | [`Circuits/A02_PWM_Fan/`](Group07_ATmega328P/Circuits/A02_PWM_Fan/) | 5/5 PASS | 9/9 PASS |
| `A03` | **ThermoGuard-328 Fan Controller** | [`Circuits/A03_ThermoGuard/`](Group07_ATmega328P/Circuits/A03_ThermoGuard/) | **14/14 PASS** | **28/28 PASS** |
| | **Total** | | **46/46 PASS** | **77/77 PASS** |

Each circuit folder contains `Source/` (`main.c`/`main.asm` + `Makefile`), `Firmware/` (pre-built `.hex`), `Simulation/` (`.sim1`), and `Results/` (screenshots, `test_record.csv`, `simavr_log.txt`, `build_log.txt`).

---

## Quick Start

### 1. Run in SimulIDE (No Compiler Needed)
1. Open `Group07_ATmega328P/Circuits/A03_ThermoGuard/Simulation/A03_ThermoGuard.sim1` in **SimulIDE 1.1.0**.
2. Right-click the ATmega328P → **Load firmware** → select `Firmware/A03_ThermoGuard.hex`.
3. Verify the chip clock is set to **16 MHz** and press the Power button.
4. Open the Serial Monitor at **9600 baud, 8N1**.

### 2. Build Firmware from Source
```bash
cd Group07_ATmega328P/Circuits/A03_ThermoGuard/Source
make
# Output: build/A03_ThermoGuard.hex
```
Toolchain used: `avr-gcc 7.3.0`, `avr-libc 2.0.0`, `avra 1.4.2` (B02 only), `GNU make`. On Windows, you can also use Microchip Studio 7.0 or WinAVR/avr-gcc.

Compiled footprint (`A03_ThermoGuard.elf`):
- **Flash (`text + data`):** 6,882 bytes (~21% of 32 KB)
- **SRAM (`data + bss`):** 602 bytes (~29% of 2 KB)

### 3. Flash to Real Hardware (`avrdude`)
```bash
avrdude -p m328p -c arduino -P COM3 -b 115200 \
  -U flash:w:Group07_ATmega328P/Circuits/A03_ThermoGuard/Firmware/A03_ThermoGuard.hex:i
```
*(Replace `COM3` with your serial port, e.g., `/dev/ttyUSB0` or `/dev/ttyACM0` on Linux/macOS.)*

### 4. Interactive Demo Scripts (Python)
We provide two ready-to-run demo scripts in [`demo/`](demo/):
- **Live hardware serial monitor & CSV logger** (requires `pyserial`):
  ```bash
  python demo/serial_monitor_demo.py --port COM3 --baud 9600 --log thermo_log.csv
  ```
- **Offline control-law & telemetry simulator** (no hardware required):
  ```bash
  python demo/demo_thermoguard_sim.py
  ```

---

## Serial Commands (`9600 8N1`)

| Key | Command | Action |
| :---: | --- | --- |
| `?` | Help | Prints available commands |
| `s` / `S` | Status | Prints EEPROM-stored `Tmax` and alarm count |
| `m` / `M` | Mode toggle | Switches between `AUTO` and `MANUAL` |
| `a` / `A` | Acknowledge | Silences buzzer and acknowledges latched alarm |
| `c` / `C` | Clear stats | Resets EEPROM `Tmax` (`--.-`) and alarm count (`0`) |
| `h` / `H` | Hang test | Disables `wdt_reset()` to demonstrate ~1 s watchdog reset |

Sample UART output:
```text
# ThermoGuard-328 v1.0 - Group 7 (ATmega328P @ 16 MHz)
# reset cause: POWER-ON
# stored Tmax=--.- C, alarms=0
time_s,temp_C,set_C,duty_pct,mode,state,adc_ntc,adc_set
3,32.1,30.0,44,AUTO,WARN,443,511
# EVENT ALARM T=36.0 count=1
4,36.0,30.0,100,AUTO,ALRM,407,511
# EVENT ACK
```

---

## Verification & Test Results

Run the automated `simavr` test suite on Ubuntu/Debian (`gcc`, `libsimavr-dev`, `libsimavrparts1`, `libelf-dev`):
```bash
sh Group07_ATmega328P/Support/Automatic_tests/run_tests.sh
```

| Test Stage | Result | Evidence |
| --- | :---: | --- |
| SimulIDE Visual/Manual Verification (B01–A03) | **46 / 46 PASS** | `Circuits/*/Results/test_record.csv` & screenshots |
| Automated `simavr` Regression Suite (B01–A03) | **77 / 77 PASS** | `Circuits/*/Results/simavr_log.txt` |

---

## Documentation & Deliverables

- **[Full Simulation Manual (PDF)](Group07_ATmega328P/Manual/Group07_ATmega328P_Simulation_Manual_EEEEIU24001_ThaiLyAn.pdf)** — Complete manual covering theory, wiring, source code, and test verification for all 8 circuits.
- **[Presentation Slides (PDF)](Group07_ATmega328P/Slides/Group07_ATmega328P_Slides_EEEEIU24001_ThaiLyAn.pdf)** · **[PPTX](Group07_ATmega328P/Slides/Group07_ATmega328P_Slides.pptx)**
- **[Hardware Guide & BOM](docs/HARDWARE.md)** — Component list, wiring notes, soldered PCB checklist.
- **[System Architecture](docs/ARCHITECTURE.md)** — Control law, FSM, EEPROM map, and memory usage.
- **[Live Demo & Video Script](docs/DEMO_GUIDE.md)** — Step-by-step script for demonstrating the real soldered circuit.
- **[Vietnamese Guide (`README.vi.md`)](README.vi.md)** — Tóm tắt dự án & hướng dẫn nhanh bằng tiếng Việt.

---

## Team — Group 07

| Member | Student ID | Role |
| --- | --- | --- |
| **Thái Lý An** | `EEEEIU24001` | Group Leader |
| **Mateo Fabián Mantese Masegosa** | `EE26EX010` | Member |
| **Lương Khúc Khoa Nguyên** | `ITITIU24039` | Member |
| **Nguyễn Tư An** | `EEACIU24003` | Member |
| **Nguyễn Trần Minh Thiên** | `EEACIU24106` | Member |
| **Nguyễn Huyền Đồng** | `EEACIU24023` | Member |

---

## License

This project is released under the [MIT License](LICENSE).
