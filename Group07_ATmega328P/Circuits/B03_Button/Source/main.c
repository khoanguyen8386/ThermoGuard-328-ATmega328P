/*
 * B03_Button - main.c
 * B03: digital input with internal pull-ups, polling, external interrupt
 *         (INT0) and pin-change interrupt (PCINT4)
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PD2 / D2  / 4   BTN1 -> INT0, falling edge    -> toggles yellow LED
 *   PD3 / D3  / 5   BTN2 -> polled in main loop   -> red LED on while held
 *   PB4 / D12 / 18  BTN3 -> PCINT4 (pin change)   -> toggles green LED
 *   PB0 / D8  / 14  green LED,  PB1 / D9 / 15 yellow LED,  PB2 / D10 / 16 red LED
 *   PB5 / D13 / 19  heartbeat LED (shows the main loop is running)
 * Buttons: one side to the MCU pin, other side to GND (active low).
 * No external resistor is needed: the internal pull-up (20-50 k) is enabled.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>

#define LED_G   PB0
#define LED_Y   PB1
#define LED_R   PB2
#define LED_HB  PB5
#define BTN1    PD2      /* INT0   */
#define BTN2    PD3      /* polled */
#define BTN3    PB4      /* PCINT4 */

static volatile uint8_t btn1_event = 0;   /* set by INT0 ISR    */
static volatile uint8_t btn3_event = 0;   /* set by PCINT0 ISR  */

static void io_init(void)
{
    /* LEDs: outputs, start low */
    DDRB  |= (1 << LED_G) | (1 << LED_Y) | (1 << LED_R) | (1 << LED_HB);
    PORTB &= (uint8_t)~((1 << LED_G) | (1 << LED_Y) | (1 << LED_R) | (1 << LED_HB));

    /* Buttons: inputs (DDR = 0) with pull-up (PORT = 1) */
    DDRD  &= (uint8_t)~((1 << BTN1) | (1 << BTN2));
    PORTD |= (1 << BTN1) | (1 << BTN2);
    DDRB  &= (uint8_t)~(1 << BTN3);
    PORTB |= (1 << BTN3);
}

static void interrupts_init(void)
{
    /* INT0 on falling edge: ISC01 = 1, ISC00 = 0 */
    EICRA = (EICRA & (uint8_t)~((1 << ISC01) | (1 << ISC00))) | (1 << ISC01);
    EIFR  = (1 << INTF0);          /* clear any pending flag (write 1) */
    EIMSK |= (1 << INT0);          /* enable INT0                      */

    /* Pin-change interrupt on PB4 = PCINT4, group PCIE0 (PCINT7..0) */
    PCMSK0 |= (1 << PCINT4);
    PCIFR   = (1 << PCIF0);
    PCICR  |= (1 << PCIE0);

    sei();                         /* global interrupt enable (I bit) */
}

ISR(INT0_vect)
{
    btn1_event = 1;                /* keep ISRs short: just flag the event */
}

ISR(PCINT0_vect)
{
    /* A pin change fires on BOTH edges: react only when BTN3 is now low */
    if (!(PINB & (1 << BTN3))) {
        btn3_event = 1;
    }
}

int main(void)
{
    uint8_t loops = 0;

    io_init();
    interrupts_init();

    for (;;) {
        /* 1) Polled input: red LED follows BTN2 (pressed = low) */
        if (!(PIND & (1 << BTN2))) PORTB |= (1 << LED_R);
        else                       PORTB &= (uint8_t)~(1 << LED_R);

        /* 2) Event from INT0: toggle yellow LED, then debounce */
        if (btn1_event) {
            PINB = (1 << LED_Y);           /* toggle */
            _delay_ms(50);                 /* ignore contact bounce */
            EIFR = (1 << INTF0);           /* discard bounces latched meanwhile */
            btn1_event = 0;
        }

        /* 3) Event from PCINT4: toggle green LED, then debounce */
        if (btn3_event) {
            PINB = (1 << LED_G);
            _delay_ms(50);
            PCIFR = (1 << PCIF0);
            btn3_event = 0;
        }

        /* 4) Heartbeat: toggle PB5 every 50 x 10 ms = 0.5 s */
        _delay_ms(10);
        if (++loops >= 50) {
            loops = 0;
            PINB = (1 << LED_HB);
        }
    }
}
