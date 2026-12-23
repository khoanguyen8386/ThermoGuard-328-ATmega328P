#!/bin/sh
# Compiles the test programs and runs them on the firmware in ../../Circuits.
# Ubuntu / Debian packages: gcc libsimavr-dev libsimavrparts1 libelf-dev
cd "$(dirname "$0")" || exit 1
C=../../Circuits; I=/usr/include/simavr; mkdir -p log
gcc -O2 -w -I$I harness.c  -o harness  -lsimavrparts -lsimavr -lelf -lm || exit 1
gcc -O2 -w -I$I test_b04.c -o test_b04 -lsimavr -lelf -lm || exit 1
for id in B01_LED B02_LED_ASM B03_Button B04_7Segment B05_LCD_Timer A01_Temperature A02_PWM_Fan A03_ThermoGuard; do
  hex=$C/$id/Firmware/$id.hex
  case $id in
    B02*) ./harness B01 $hex ;;
    B04*) ./test_b04 $hex ;;
    *)    ./harness "${id%%_*}" $hex ;;
  esac 2>&1 | grep -a -v hd44780_write > log/$id.txt
  printf '%-18s PASS %2d   FAIL %2d\n' $id "$(grep -a -c PASS log/$id.txt)" "$(grep -a -c FAIL log/$id.txt)"
done
