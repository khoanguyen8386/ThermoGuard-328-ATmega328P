# B02_LED_ASM - build with avra (any system); on Windows use a Microchip Studio "AVR Assembler Project" instead
# usage:  make        -> build/B02_LED_ASM.hex   (load this file in SimulIDE)
TARGET = B02_LED_ASM

all: build/$(TARGET).hex

build/$(TARGET).hex: main.asm
	mkdir -p build
	cp main.asm build/$(TARGET).asm
	cd build && avra $(TARGET).asm

clean:
	rm -rf build
