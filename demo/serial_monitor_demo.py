#!/usr/bin/env python3
"""
ThermoGuard-328 Live Serial Monitor & Interactive Demo Tool
---------------------------------------------------------
Reads 9600 8N1 CSV telemetry from the ATmega328P over UART, prints formatted
live status lines, logs telemetry to a CSV file, and lets you send single-char
commands (?, s, m, a, c, h) interactively from the terminal.

Requirements:
    pip install pyserial

Usage:
    python demo/serial_monitor_demo.py --port COM3 --baud 9600 --log thermo_log.csv
"""

import argparse
import csv
import sys
import threading
import time

try:
    import serial
except ImportError:
    print("Error: pyserial is not installed. Run: pip install pyserial")
    sys.exit(1)


def reader_loop(ser: serial.Serial, csv_writer, csv_file, stop_event: threading.Event):
    while not stop_event.is_set():
        try:
            raw = ser.readline()
        except serial.SerialException as exc:
            print(f"\n[Serial disconnected: {exc}]")
            stop_event.set()
            break

        if not raw:
            continue

        line = raw.decode("utf-8", errors="replace").strip()
        if not line:
            continue

        # Comment/event lines from firmware start with '#'
        if line.startswith("#"):
            print(f"\033[93m{line}\033[0m")
            continue

        if line.startswith("time_s,"):
            print(f"\033[96m{line}\033[0m")
            continue

        parts = line.split(",")
        if len(parts) == 8:
            t_s, temp_c, set_c, duty, mode, state, adc_ntc, adc_set = parts
            print(
                f"t={t_s:>4}s | T={temp_c:>5}C | Set={set_c:>4}C | "
                f"Fan={duty:>3}% | {mode:<4} | {state:<4} | "
                f"ADC(ntc={adc_ntc:>4}, set={adc_set:>4})"
            )
            if csv_writer is not None:
                csv_writer.writerow(parts)
                csv_file.flush()
        else:
            print(line)


def main():
    parser = argparse.ArgumentParser(description="ThermoGuard-328 Serial Monitor Demo")
    parser.add_argument("--port", required=True, help="Serial port (e.g., COM3 or /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=9600, help="Baud rate (default: 9600)")
    parser.add_argument("--log", default="", help="Optional CSV output path")
    args = parser.parse_args()

    print(f"Connecting to {args.port} at {args.baud} baud (8N1)...")
    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.5)
    except serial.SerialException as exc:
        print(f"Failed to open serial port: {exc}")
        sys.exit(1)

    csv_file = None
    csv_writer = None
    if args.log:
        csv_file = open(args.log, "w", newline="", encoding="utf-8")
        csv_writer = csv.writer(csv_file)
        csv_writer.writerow(
            ["time_s", "temp_C", "set_C", "duty_pct", "mode", "state", "adc_ntc", "adc_set"]
        )
        print(f"Logging telemetry to: {args.log}")

    print("Commands: ? (help), s (status), m (mode), a (ack), c (clear), h (WDT hang), q (quit)")
    print("-" * 78)

    stop_event = threading.Event()
    t = threading.Thread(target=reader_loop, args=(ser, csv_writer, csv_file, stop_event), daemon=True)
    t.start()

    try:
        while not stop_event.is_set():
            cmd = input().strip()
            if not cmd:
                continue
            if cmd.lower() == "q":
                break
            ch = cmd[0].encode("ascii", errors="ignore")
            if ch:
                ser.write(ch)
                time.sleep(0.05)
    except (KeyboardInterrupt, EOFError):
        pass
    finally:
        stop_event.set()
        ser.close()
        if csv_file is not None:
            csv_file.close()
        print("\nClosed serial monitor.")


if __name__ == "__main__":
    main()
