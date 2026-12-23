# A03_ThermoGuard - build with AVR-GCC (Windows: WinAVR / Microchip Studio toolchain, macOS / Linux: avr-gcc + avr-libc)
# usage:  make        -> build/A03_ThermoGuard.hex   (load this file in SimulIDE)
#         make clean
MCU     = atmega328p
F_CPU   = 16000000UL
TARGET  = A03_ThermoGuard
CFLAGS  = -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Og -g2 -Wall -Wextra -std=gnu99 -funsigned-char -funsigned-bitfields \
          -ffunction-sections -fdata-sections -fpack-struct -fshort-enums
LDFLAGS = -mmcu=$(MCU) -Wl,--gc-sections -Wl,--start-group -lm -Wl,--end-group

all: build/$(TARGET).hex

build/$(TARGET).hex: build/$(TARGET).elf
	avr-objcopy -O ihex -R .eeprom -R .fuse -R .lock -R .signature -R .user_signatures $< $@
	avr-size $<

build/$(TARGET).elf: main.c
	mkdir -p build
	avr-gcc $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -rf build
