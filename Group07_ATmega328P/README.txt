GROUP 07 - ATmega328P SIMULATION MANUAL
EE083IU Micro-processing Systems, International University, VNU-HCM
Microcontroller: ATmega328P-PU, 28-pin PDIP, 16 MHz

FOLDERS
  Manual/     simulation manual (PDF)
  Slides/     presentation (PPTX and PDF)
  Circuits/   one folder per circuit ID:
                Source/      program and Makefile
                Firmware/    tested HEX file
                Simulation/  SimulIDE circuit (.sim1)
                Results/     screenshots, test_record.csv, simavr_log.txt, build_log.txt
  Support/    Automatic_tests/  test programs for simavr and run_tests.sh

SOFTWARE VERSIONS
  SimulIDE          1.1.0 (build 1912, Linux) for the final tests
                    1.1.0-SR2 (Windows) for the first tests on 4 November 2026
  avr-gcc           7.3.0
  avr-libc          2.0.0
  avra              1.4.2 (circuit B02 only)
  GNU make          any version
  Microchip Studio  7.0.2594 (Windows alternative to avr-gcc and make)
  simavr            1.6 (automatic tests only)

CIRCUIT ID -> CHAPTER, PAGE, FOLDER   (page = number printed on the page)
  ID    Title                               Chapter  Page  Folder
  B01   LED Output                          4        12    Circuits/B01_LED/
  B02   The LED Program in Assembly         5        18    Circuits/B02_LED_ASM/
  B03   Button Input                        6        23    Circuits/B03_Button/
  B04   Two-Digit 7-Segment Counter         7        30    Circuits/B04_7Segment/
  B05   LCD Clock with Timer1               8        37    Circuits/B05_LCD_Timer/
  A01   Thermometer with ADC and USART      9        44    Circuits/A01_Temperature/
  A02   Fan Speed Control with PWM          10       53    Circuits/A02_PWM_Fan/
  A03   ThermoGuard-328 Fan Controller      11       61    Circuits/A03_ThermoGuard/

QUICK START (no compiler needed)
  1. Extract the ZIP file to a new folder.
  2. Start SimulIDE and open Circuits/B01_LED/Simulation/B01_LED.sim1.
  3. Right-click the ATmega328P, choose Load firmware, and select
     Circuits/B01_LED/Firmware/B01_LED.hex.
  4. Check that the frequency of the chip is 16 MHz. Press the power button.
  5. The LEDs light green 1 s, yellow 0.5 s, red 1 s; the blue LED blinks.

REBUILD A PROGRAM
  Open a terminal in Circuits/<ID>/Source and type:  make
  The new file is build/<ID>.hex. With avr-gcc 7.3.0 it is identical to the
  file in Firmware/. On Windows see Section 3.3 of the manual.

INPUTS AND SERIAL SETTINGS
  Serial (A01, A02, A03): 9600 baud, 8 data bits, no parity, 1 stop bit
  B03   three push-buttons: hold each one for about 0.5 s
  B04   push-buttons UP, DOWN, RESET
  A01   NTC 0 to 100 C; potentiometer 0 to 10 kOhm
  A02   potentiometer SPEED, 0 to 100 %
  A03   NTC and SETPOINT potentiometer; buttons MODE and ACK;
        serial commands: see Section 11.4 of the manual
  B01, B02 and B05 need no input.
  The input values and results of every test are in Results/test_record.csv.

EXTRA CIRCUITS OF A01
  A01_Temperature_NTC_open.sim1    sensor wire removed   (test A01-T4)
  A01_Temperature_NTC_short.sim1   sensor bridged        (test A01-T5)
  A01_Temperature_AREF_open.sim1   first version, AREF not connected (Section 9.4)
