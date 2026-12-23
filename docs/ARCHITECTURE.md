# System Architecture (`A03_ThermoGuard`)

## Control Law

![ThermoGuard-328 Control Law](../assets/chart_control_law.png)

In **`AUTO` mode**, the fan duty cycle $D$ depends on the temperature error $e = T - T_{\text{set}}$:

- **Turn-on / Turn-off Hysteresis:**
  - Fan enables when $T \ge T_{\text{set}}$
  - Fan disables when $T < T_{\text{set}} - 1.0\,^\circ\text{C}$
- **Proportional Band (10.0°C span):**
  $$D = 30\% + \frac{T - T_{\text{set}}}{10.0\,^\circ\text{C}} \times 70\%, \quad \text{clamped to } [30\%, 100\%]$$
- **Over-Temperature Safety Override:** When $T \ge T_{\text{set}} + 5.0\,^\circ\text{C}$, the alarm latches and duty is forced to **100%**.
- **Fault Fail-Safe:** If `ADC0 < 10` (shorted NTC) or `ADC0 > 1013` (open NTC), the controller enters `FLT` and forces **100% fan duty**.
- **Zero-Duty Disconnect:** When `duty_pct == 0`, Timer0 `COM0A1` is cleared and `PD6` is driven `LOW` directly, avoiding the Fast PWM `1/256` narrow spike.

In **`MANUAL` mode**, the setpoint is frozen and fan duty tracks the potentiometer (`ADC1`) linearly from **0% to 100%**.

---

## Finite State Machine (FSM)

![ThermoGuard-328 State Diagram](../assets/fig_6_4_states.png)

| State | LCD Tag | Green (`PB0`) | Yellow (`PB1`) | Red (`PB2`) | Buzzer (`PB3`) | Fan Duty |
| --- | :---: | :---: | :---: | :---: | :---: | --- |
| Normal | `NORM` | ON | OFF | OFF | OFF | 0% (or 30% in hysteresis) |
| Warning | `WARN` | OFF | ON | OFF | OFF | 30% → 100% (proportional) |
| Alarm (unacked) | `ALRM` | OFF | OFF | Blink 2 Hz | Blink 2 Hz | 100% |
| Alarm (acked) | `ACK ` | OFF | OFF | ON (steady) | OFF | 100% (while $T \ge T_{\text{set}} + 5\,^\circ\text{C}$) |
| Sensor Fault | `FLT ` | OFF | Blink 2 Hz | Inv. blink 2 Hz | Blink 2 Hz | 100% (fail-safe) |

---

## Scheduler & Timing

Timer1 runs in CTC mode (`clk/64`, `OCR1A = 2499`) generating a **10 ms (100 Hz)** system tick (`g_ticks`). All periodic tasks run cooperatively from the superloop:

| Task | Period | Function |
| --- | :---: | --- |
| Heartbeat LED (`PB5`) | 500 ms toggle (1 Hz) | Executed directly inside `TIMER1_COMPA_vect` |
| Control Step (`control_step`) | 100 ms (10 ticks) | Reads ADC0/ADC1 (16× avg), updates FSM & PWM |
| Outputs Blink (`outputs_update`) | 250 ms (25 ticks) | Drives LEDs & buzzer at 2 Hz blink rate |
| LCD Refresh (`lcd_update`) | 500 ms (50 ticks) | Refreshes 16×2 HD44780 display |
| UART CSV Log (`log_csv`) | 1000 ms (100 ticks) | Transmits CSV telemetry row at 9600 8N1 |
| Watchdog Reset | Every loop | `wdt_reset()` with 1 s timeout (`WDTO_1S`) |

---

## EEPROM Memory Map

Register-level EEPROM access (`EEAR`, `EEDR`, `EECR`) with write-avoidance (skips writing equal bytes) and atomic `EEMPE` → `EEPE` sequence:

| Address | Size | Name | Description |
| :---: | :---: | --- | --- |
| `0x00` | 1 byte | `EE_MAGIC` | Signature byte `0x47` (`'G'` for Group 7); initializes blank EEPROM |
| `0x01–0x02` | 2 bytes | `EE_TMAX` | Peak recorded temperature (`int16_t`, tenths of °C, little-endian); updated only when delta ≥ 0.5°C to reduce wear |
| `0x03` | 1 byte | `EE_ALARMS` | Cumulative alarm count (`uint8_t`, saturates at 255) |

---

## Firmware Footprint

![Memory Usage Chart](../assets/chart_memory_usage.png)

Built with `avr-gcc 7.3.0`, `-Og -Wl,--gc-sections`:
- `.text`: 6,314 bytes
- `.data`: 568 bytes
- `.bss`: 34 bytes
- **Total Flash:** 6,882 bytes (21.0% of 32 KB)
- **Total SRAM:** 602 bytes (29.4% of 2 KB)
