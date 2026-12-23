#!/usr/bin/env python3
"""
ThermoGuard-328 Offline Control Law & Telemetry Simulator
---------------------------------------------------------
Mirrors the exact firmware control logic from:
    Group07_ATmega328P/Circuits/A03_ThermoGuard/Source/main.c

No hardware required. Demonstrates hysteresis, proportional PWM fan speed,
latched over-temperature alarm, ACK clearing, and UART CSV output format.

Usage:
    python demo/demo_thermoguard_sim.py
"""

SET_C = 30.0
HYST_C = 1.0
PROP_BAND_C = 10.0
ALARM_MARGIN_C = 5.0
FAN_MIN_PCT = 30


class ThermoGuardSim:
    def __init__(self, setpoint_c: float = SET_C):
        self.set_c = setpoint_c
        self.mode = "AUTO"
        self.fan_on = False
        self.alarm_latched = False
        self.alarm_acked = False
        self.alarm_count = 0
        self.tmax_c = None

    def step(self, temp_c: float, ack: bool = False):
        if ack and self.alarm_latched and not self.alarm_acked:
            self.alarm_acked = True
            print("# EVENT ACK")

        if self.tmax_c is None or temp_c > self.tmax_c:
            self.tmax_c = temp_c

        alarm_cond = temp_c >= (self.set_c + ALARM_MARGIN_C)
        if alarm_cond and not self.alarm_latched:
            self.alarm_latched = True
            self.alarm_acked = False
            self.alarm_count += 1
            print(f"# EVENT ALARM T={temp_c:.1f} count={self.alarm_count}")

        if self.alarm_latched and self.alarm_acked and not alarm_cond:
            self.alarm_latched = False
            print("# EVENT ALARM CLEARED")

        if not self.fan_on and temp_c >= self.set_c:
            self.fan_on = True
        elif self.fan_on and temp_c < (self.set_c - HYST_C):
            self.fan_on = False

        if alarm_cond:
            duty = 100
        elif self.fan_on:
            err = max(0.0, temp_c - self.set_c)
            duty = int(FAN_MIN_PCT + (err * (100 - FAN_MIN_PCT)) / PROP_BAND_C)
            duty = min(100, duty)
        else:
            duty = 0

        if self.alarm_latched:
            state = "ACK" if self.alarm_acked else "ALRM"
        elif temp_c >= self.set_c:
            state = "WARN"
        else:
            state = "NORM"

        return duty, state


def main():
    sim = ThermoGuardSim(setpoint_c=30.0)
    scenario = [
        (25.0, False),
        (29.5, False),
        (30.5, False),
        (32.0, False),
        (36.0, False),
        (36.0, True),
        (29.5, False),
        (28.5, False),
    ]

    print("# ThermoGuard-328 Offline Demo Simulation (matches main.c control law)")
    print("time_s,temp_C,set_C,duty_pct,mode,state")
    for t, (temp, ack) in enumerate(scenario, start=1):
        duty, state = sim.step(temp, ack=ack)
        print(f"{t},{temp:.1f},{sim.set_c:.1f},{duty},{sim.mode},{state}")
    print(f"# stored Tmax={sim.tmax_c:.1f} C, alarms={sim.alarm_count}")


if __name__ == "__main__":
    main()
