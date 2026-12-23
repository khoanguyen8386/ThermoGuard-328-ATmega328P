# Live Hardware Demo & Video Recording Guide

Use this step-by-step script when demonstrating the real soldered **ThermoGuard-328** circuit in person or recording a demo video (~2–3 minutes).

---

## Pre-Demo Setup

1. Flash `A03_ThermoGuard.hex` to the board:
   ```bash
   avrdude -p m328p -c arduino -P COM3 -b 115200 \
     -U flash:w:Group07_ATmega328P/Circuits/A03_ThermoGuard/Firmware/A03_ThermoGuard.hex:i
   ```
2. Start the live serial monitor on your laptop (placed beside the circuit so both LCD and terminal appear in the frame):
   ```bash
   python demo/serial_monitor_demo.py --port COM3 --baud 9600 --log demo_run.csv
   ```
3. Set the potentiometer so setpoint `S` reads ~`30.0C` at room temperature (~`25–27C`).

---

## Recommended Demo Flow (2–3 Minutes)

| Time | Action | Expected Hardware & Terminal Response |
| :---: | --- | --- |
| `0:00 – 0:15` | **Power-On & Splash Screen** | LCD shows `ThermoGuard-328` + stored `Tmax` & `Al:` for 1.5 s. Terminal prints `# reset cause: POWER-ON` and CSV header. Blue heartbeat LED blinks at 1 Hz. |
| `0:15 – 0:30` | **Normal State (`NORM`)** | Green LED ON, fan OFF (`0%`). LCD: `T: ~25C S:30.0C / AUTO F: 0% NORM`. |
| `0:30 – 0:55` | **Warning / Proportional Cooling (`WARN`)** | Gently warm the NTC thermistor with fingers (or warm air). Once `T ≥ S`, yellow LED turns ON and fan starts spinning proportionally (30% → 100%). |
| `0:55 – 1:15` | **Over-Temperature Alarm (`ALRM`)** | Continue warming until `T ≥ S + 5.0°C` (or lower setpoint pot slightly). Red LED + buzzer blink at 2 Hz, fan jumps to `100%`, terminal logs `# EVENT ALARM`. |
| `1:15 – 1:30` | **Acknowledge (`ACK`) & Cool-Down** | Press the physical `ACK` button (`INT1`). Buzzer silences, red LED becomes steady, terminal logs `# EVENT ACK`. Let NTC cool below alarm threshold → returns to `NORM`. |
| `1:30 – 1:50` | **Manual Mode (`MAN`)** | Press `MODE` button (`INT0`). Turn potentiometer from min to max to demonstrate live `0% → 100%` manual PWM speed control while setpoint stays frozen. Press `MODE` again to return to `AUTO`. |
| `1:50 – 2:10` | **Serial Commands & Watchdog Recovery** | Type `?` (help), `s` (stored `Tmax` & alarm count from EEPROM), then `h` (hang test). MCU stops responding for ~1 s, then **automatically reboots** printing `# reset cause: WATCHDOG` while keeping EEPROM stats intact! |
| `2:10 – 2:25` | **Clear Stats (Optional)** | Type `c` to reset stored `Tmax` and `alarms=0`, showing clean `# stats cleared`. |

---

## Tips for Uploading Video to GitHub

GitHub limits individual file uploads in regular git commits to **100 MB** (and recommends keeping repos lightweight). Recommended options:
1. **Short clip (< 25 MB):** Save as `media/demo_video.mp4` and drag-and-drop it into the GitHub web `README.md` editor to get a native inline player, **or** commit a short preview GIF (`media/demo_preview.gif`).
2. **Full HD video (> 25 MB):** Upload to YouTube (Unlisted or Public) and embed a clickable thumbnail image in `README.md`.
