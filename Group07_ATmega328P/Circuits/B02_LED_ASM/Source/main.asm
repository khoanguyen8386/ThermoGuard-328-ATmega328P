;
; B02_LED_ASM - main.asm
; B02: the LED program of B01_LED written in AVR assembly for the
; "C vs ASM" comparison: green 1.0 s -> yellow 0.5 s -> red 1.0 s, heartbeat
; on PB5 toggles every 250 ms.
;
; Group 7 - ATmega328P @ 16 MHz. Microchip Studio: New Project -> Assembler ->
; AVR Assembler Project, device ATmega328P. Same pins as the C version:
;   PB0 green, PB1 yellow, PB2 red, PB5 heartbeat
;
.include "m328Pdef.inc"          ; device definitions (Microchip Studio adds it too)

.cseg
.org 0x0000
        rjmp    RESET

RESET:
        ldi     r16, high(RAMEND)    ; stack pointer -> top of SRAM (0x08FF)
        out     SPH, r16
        ldi     r16, low(RAMEND)
        out     SPL, r16

        ldi     r16, (1<<PB0)|(1<<PB1)|(1<<PB2)|(1<<PB5)
        out     DDRB, r16            ; LED pins as outputs
        clr     r16
        out     PORTB, r16           ; all LEDs off

MAIN:
        ldi     r17, (1<<PB0)        ; green, 4 x 250 ms
        rcall   SHOW
        ldi     r18, 4
        rcall   WAIT
        ldi     r17, (1<<PB1)        ; yellow, 2 x 250 ms
        rcall   SHOW
        ldi     r18, 2
        rcall   WAIT
        ldi     r17, (1<<PB2)        ; red, 4 x 250 ms
        rcall   SHOW
        ldi     r18, 4
        rcall   WAIT
        rjmp    MAIN

; PORTB = (PORTB & 0b11111000) | r17   (keeps PB5 unchanged)
SHOW:
        in      r16, PORTB
        andi    r16, 0xF8
        or      r16, r17
        out     PORTB, r16
        ret

; wait r18 x 250 ms, toggling PB5 after each step (write 1 to PINB5 = toggle)
WAIT:
        rcall   DELAY_250MS
        ldi     r16, (1<<PB5)
        out     PINB, r16
        dec     r18
        brne    WAIT
        ret

; 4,000,000 cycles = 250 ms at 16 MHz (3 nested 8-bit counters)
DELAY_250MS:
        ldi     r20, 21
        ldi     r21, 75
        ldi     r22, 191
D1:     dec     r22
        brne    D1
        dec     r21
        brne    D1
        dec     r20
        brne    D1
        nop
        ret
