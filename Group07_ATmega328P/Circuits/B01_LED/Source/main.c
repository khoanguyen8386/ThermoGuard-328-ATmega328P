/*
 * B01_LED - main.c
 * B01: GPIO output - status-LED sequence with a heartbeat LED
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 * Toolchain: Microchip Studio 7 (AVR-GCC), device ATmega328P
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PB0 / D8  / 14  green LED   (NORMAL)
 *   PB1 / D9  / 15  yellow LED  (WARNING)
 *   PB2 / D10 / 16  red LED     (ALARM)
 *   PB5 / D13 / 19  heartbeat LED (the "L" LED on the UNO board)
 * Each LED: MCU pin -> 330 ohm -> LED anode, LED cathode -> GND (active high)
 */
#ifndef F_CPU
#define F_CPU 16000000UL          /* must match the 16 MHz clock of the UNO */
#endif

#include <avr/io.h>
#include <util/delay.h>

#define LED_G   PB0
#define LED_Y   PB1
#define LED_R   PB2
#define LED_HB  PB5
#define STATUS_MASK ((1 << LED_G) | (1 << LED_Y) | (1 << LED_R))

/* Configure PB0, PB1, PB2 and PB5 as outputs, all LEDs off */
static void gpio_init(void)
{
    DDRB  |= STATUS_MASK | (1 << LED_HB);     /* DDRx bit = 1 -> output   */
    PORTB &= (uint8_t)~(STATUS_MASK | (1 << LED_HB)); /* PORTx bit = 0 -> low */
}

/* Light exactly the status LEDs given in 'mask' (read-modify-write of PORTB) */
static void show_status(uint8_t mask)
{
    PORTB = (uint8_t)((PORTB & ~STATUS_MASK) | (mask & STATUS_MASK));
}

/* Wait n x 250 ms; toggle the heartbeat LED every 250 ms.
 * Writing 1 to a PINx bit toggles PORTx on the ATmega328P (not on ATmega32). */
static void wait_250ms_steps(uint8_t n)
{
    while (n--) {
        _delay_ms(250);
        PINB = (1 << LED_HB);
    }
}

int main(void)
{
    gpio_init();

    for (;;) {
        show_status(1 << LED_G);   /* green  1.0 s */
        wait_250ms_steps(4);
        show_status(1 << LED_Y);   /* yellow 0.5 s */
        wait_250ms_steps(2);
        show_status(1 << LED_R);   /* red    1.0 s */
        wait_250ms_steps(4);
    }
}
