# Hardware Guide & Bill of Materials (`A03_ThermoGuard`)

This document covers the hardware components, wiring, and bring-up checklist for both the **breadboard prototype** and the **final soldered PCB / perfboard**.

![Breadboard Prototype](../assets/hardware_prototype.jpg)

---

## Bill of Materials (BOM)

| Qty | Component | Specification / Value | Role |
| :---: | --- | --- | --- |
| 1 | Microcontroller | ATmega328P-PU (PDIP-28) or Arduino UNO Rev3 | Main controller @ 16 MHz |
| 1 | NTC Thermistor | 10 kΩ @ 25°C, B = 3455 K | Temperature sensor (`ADC0`) |
| 1 | Fixed Resistor (NTC divider) | 10 kΩ, 1/4 W | Upper leg of NTC voltage divider |
| 1 | Potentiometer | 10 kΩ linear | Setpoint (`AUTO`) / fan duty (`MANUAL`) on `ADC1` |
| 1 | LCD Display | HD44780 16×2 character LCD | 4-bit parallel display (`PC2–PC5`, `PD4`, `PD7`) |
| 1 | Trimpot (LCD contrast) | 10 kΩ | Contrast voltage (`V0`) for LCD |
| 1 | DC Cooling Fan | 5 V DC brushless fan (or 12 V with external supply) | Controlled load |
| 1 | N-Channel MOSFET / NPN Transistor | Logic-level N-MOSFET (e.g., IRLZ44N) or NPN driver | Low-side PWM fan driver |
| 1 | Flyback Diode | 1N4007 (or 1N4148 for small 5 V fans) | Inductive kickback protection across fan |
| 1 | Gate Resistor | 100 Ω | Limits gate inrush current from `PD6` |
| 1 | Gate Pull-down Resistor | 10 kΩ | Keeps fan off during MCU reset / Hi-Z |
| 1 | Active Buzzer | 5 V DC piezo buzzer | Alarm / fault audible alert (`PB3`) |
| 4 | Status LEDs | Green, Yellow, Red, Blue (5 mm) | `NORM`, `WARN`, `ALRM`, `Heartbeat` |
| 4 | LED Current-Limiting Resistors | 220 Ω – 330 Ω | Series resistors for LEDs |
| 2 | Tactile Push-Buttons | SPST momentary | `MODE` (`PD2`/`INT0`), `ACK` (`PD3`/`INT1`) |
| 1 | Crystal + Load Caps *(standalone only)* | 16 MHz + 2 × 22 pF | Clock source if not using UNO board |
| 1 | Reset Pull-up *(standalone only)* | 10 kΩ | Connects `RESET` (pin 1) to `+5V` |
| 2+ | Decoupling Capacitors | 100 nF ceramic | Across `VCC`/`GND`, `AVCC`/`GND`, and `AREF`/`GND` |

---

## Wiring Notes & Soldering Checklist

1. **Common Ground:** Ensure the MCU `GND`, LCD `VSS`, NTC lower leg, potentiometer lower leg, fan driver source/emitter, and external fan power supply `GND` share a solid common ground.
2. **ADC Reference Stability (`AREF` / `AVCC`):**
   - Connect `AVCC` (pin 20) to `+5V` with a 100 nF decoupling capacitor to `GND`.
   - Add a 100 nF capacitor between `AREF` (pin 21) and `GND`. Do **not** leave `AREF` floating or shorted to GND.
3. **Flyback Diode Orientation:** Place the diode in **parallel with the fan** with the **cathode (silver stripe)** pointing to `+V` (supply) and the **anode** pointing to the MOSFET drain. Reversing it will short the power supply.
4. **MOSFET Gate Pull-down:** A 10 kΩ resistor from gate to `GND` ensures the fan does not spin unpredictably while the MCU is resetting or flashing.
5. **Pre-Power Checks (Multimeter Continuity Mode):**
   - Verify no short circuit between `+5V` and `GND`.
   - Check solder joints for cold joints or solder bridges around `PC2–PC5` (LCD data bus) and `PD0`/`PD1` (UART).
   - Confirm the NTC divider reads ~2.5 V at room temperature (~25°C) on `PC0`/`A0`.
