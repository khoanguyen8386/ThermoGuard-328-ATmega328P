/*
 * B04_7Segment - main.c
 * B04: two-digit 7-segment counter (00-99) with three push-buttons,
 *         display multiplexing and software debouncing
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PD2..PD7 / D2..D7 / 4,5,6,11,12,13   segments a..f  (220 ohm each)
 *   PB0      / D8     / 14               segment g      (220 ohm)
 *   PB1      / D9     / 15               tens digit ON  (470 ohm -> NPN base)
 *   PB2      / D10    / 16               ones digit ON  (470 ohm -> NPN base)
 *   PC0      / A0     / 23               UP button    (to GND, pull-up)
 *   PC1      / A1     / 24               DOWN button  (to GND, pull-up)
 *   PC2      / A2     / 25               RESET button (to GND, pull-up)
 * Display: 2-digit COMMON-CATHODE. Each common cathode is switched to GND
 * by an NPN transistor, so a digit is ON when its PB pin is HIGH.
 * PD0/PD1 (USART RX/TX) are never touched, so the UNO can still be
 * programmed over USB with the display connected.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>

#define SEG_PORTD_MASK  0xFC              /* PD2..PD7 = segments a..f */
#define SEG_G           PB0
#define DIG_TENS        PB1
#define DIG_ONES        PB2
#define BTN_UP          PC0
#define BTN_DOWN        PC1
#define BTN_RESET       PC2
#define BTN_MASK        ((1 << BTN_UP) | (1 << BTN_DOWN) | (1 << BTN_RESET))
#define DIG_MASK        ((1 << DIG_TENS) | (1 << DIG_ONES))

#define DIGIT_ON_MS     5                 /* 2 digits x 5 ms = 10 ms frame */
#define DEBOUNCE_FRAMES 3                 /* 3 x 10 ms = 30 ms stable      */

/* Segment pattern for each digit: bit0 = a ... bit6 = g, 1 = segment ON */
static const uint8_t digit_pattern[10] = {
    0x3F,   /* 0: a b c d e f   */
    0x06,   /* 1:   b c         */
    0x5B,   /* 2: a b   d e   g */
    0x4F,   /* 3: a b c d     g */
    0x66,   /* 4:   b c     f g */
    0x6D,   /* 5: a   c d   f g */
    0x7D,   /* 6: a   c d e f g */
    0x07,   /* 7: a b c         */
    0x7F,   /* 8: a b c d e f g */
    0x6F    /* 9: a b c d   f g */
};

static void io_init(void)
{
    /* Segments a..f and g, digit enables: outputs, start OFF */
    DDRD  |= SEG_PORTD_MASK;
    PORTD &= (uint8_t)~SEG_PORTD_MASK;
    DDRB  |= (1 << SEG_G) | DIG_MASK;
    PORTB &= (uint8_t)~((1 << SEG_G) | DIG_MASK);

    /* Buttons: inputs (DDR = 0) with internal pull-up (PORT = 1) */
    DDRC  &= (uint8_t)~BTN_MASK;
    PORTC |= BTN_MASK;
}

/* Put a 7-bit pattern on the segment lines without disturbing PD0/PD1 */
static void segments_write(uint8_t pattern)
{
    PORTD = (uint8_t)((PORTD & (uint8_t)~SEG_PORTD_MASK) | (uint8_t)(pattern << 2));
    if (pattern & 0x40) PORTB |= (1 << SEG_G);
    else                PORTB &= (uint8_t)~(1 << SEG_G);
}

/* Light ONE digit with ONE value for DIGIT_ON_MS (multiplexing step) */
static void show_digit(uint8_t value, uint8_t enable_bit)
{
    PORTB &= (uint8_t)~DIG_MASK;          /* 1) blank: both digits off   */
    segments_write(digit_pattern[value]); /* 2) set the new segments     */
    PORTB |= (1 << enable_bit);           /* 3) switch this digit on     */
    _delay_ms(DIGIT_ON_MS);
}

int main(void)
{
    uint8_t count    = 0;                 /* value shown, 0..99          */
    uint8_t stable   = BTN_MASK;          /* debounced state, 1 = released */
    uint8_t last_raw = BTN_MASK;          /* previous raw sample         */
    uint8_t same     = 0;                 /* frames with an unchanged sample */

    io_init();

    for (;;) {
        /* 1) Refresh the display: tens then ones (one 10 ms frame) */
        show_digit(count / 10, DIG_TENS);
        show_digit(count % 10, DIG_ONES);

        /* 2) Sample the buttons once per frame (pressed = 0) */
        uint8_t raw = PINC & BTN_MASK;
        if (raw == last_raw) {
            if (same < DEBOUNCE_FRAMES) same++;
        } else {
            same = 0;                     /* input moved: restart timing */
            last_raw = raw;
        }

        /* 3) Accept a change only after it has been stable for 30 ms */
        if (same == DEBOUNCE_FRAMES && raw != stable) {
            uint8_t pressed = stable & (uint8_t)~raw;   /* 1 -> 0 edges */
            stable = raw;

            if (pressed & (1 << BTN_RESET))     count = 0;
            else if (pressed & (1 << BTN_UP))   count = (count >= 99) ? 0  : (uint8_t)(count + 1);
            else if (pressed & (1 << BTN_DOWN)) count = (count == 0)  ? 99 : (uint8_t)(count - 1);
        }
    }
}
