/*
 * A02_PWM_Fan - main.c
 * A02: Timer0 fast PWM - potentiometer controls fan (DC motor) speed
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PC1 / A1 / 24  ADC1: potentiometer wiper = speed command
 *   PD6 / D6 / 12  OC0A: PWM -> 100 ohm -> N-MOSFET gate (10k gate-to-GND)
 *                  MOSFET drain -> DC motor -> +5V ; source -> GND
 *                  flyback diode across the motor (cathode to +5V)
 *   PD5 / D5 / 11  OC0B: same duty -> 330 ohm -> LED (visual brightness)
 *   PD1 / D1 / 3   TXD -> serial monitor (9600 8N1), prints the duty cycle
 *   Oscilloscope channel 1 on PD6 to observe the PWM waveform
 *
 * PWM frequency = F_CPU / (prescaler * 256) = 16 MHz / (64 * 256) = 976.6 Hz
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>

#define BAUD        9600UL
#define UBRR_VALUE  ((F_CPU / (16UL * BAUD)) - 1)
#define FAN_PIN     PD6     /* OC0A */
#define LED_PIN     PD5     /* OC0B */

/* ---------------- USART0 (transmit only is enough here) ---------------- */
static void uart_init(void)
{
    UBRR0H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR0L = (uint8_t)(UBRR_VALUE);
    UCSR0B = (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

static void uart_putc(char c)
{
    while (!(UCSR0A & (1 << UDRE0))) { }
    UDR0 = (uint8_t)c;
}

static void uart_puts(const char *s) { while (*s) uart_putc(*s++); }

static void uart_put_u16(uint16_t v, uint8_t width)
{
    char buf[5];
    uint8_t i = 0;
    do { buf[i++] = (char)('0' + (v % 10)); v /= 10; } while (v && i < 5);
    while (i < width && i < 5) buf[i++] = ' ';     /* pad with spaces */
    while (i) uart_putc(buf[--i]);
}

/* ---------------- ADC ---------------- */
static void adc_init(void)
{
    ADMUX  = (1 << REFS0) | 1;                      /* AVCC reference, channel 1 */
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
    DIDR0  = (1 << ADC1D);
}

static uint16_t adc_read(void)
{
    ADCSRA |= (1 << ADSC);
    while (ADCSRA & (1 << ADSC)) { }
    return ADC;
}

/* ---------------- Timer0 PWM ---------------- */
static void pwm_init(void)
{
    DDRD  |= (1 << FAN_PIN) | (1 << LED_PIN);       /* OC0A/OC0B pins as outputs */
    PORTD &= (uint8_t)~((1 << FAN_PIN) | (1 << LED_PIN));
    TCCR0A = (1 << WGM01) | (1 << WGM00);           /* mode 3: fast PWM, TOP = 0xFF */
    TCCR0B = (1 << CS01) | (1 << CS00);             /* clk/64 -> 976.6 Hz           */
    OCR0A = 0;
    OCR0B = 0;
}

/* Set both channels to 'duty' (0..255).
 * In fast PWM, OCR = 0 still gives a 1/256 spike, so 0 % disconnects the pin.
 * OCR = 255 gives a constant high output (100 %). */
static void pwm_set(uint8_t duty)
{
    if (duty == 0) {
        TCCR0A &= (uint8_t)~((1 << COM0A1) | (1 << COM0B1));  /* pins = normal GPIO */
        PORTD  &= (uint8_t)~((1 << FAN_PIN) | (1 << LED_PIN)); /* drive low         */
    } else {
        OCR0A = duty;
        OCR0B = duty;
        TCCR0A |= (1 << COM0A1) | (1 << COM0B1);    /* non-inverting: clear on match */
    }
}

int main(void)
{
    uart_init();
    adc_init();
    pwm_init();
    uart_puts("\r\n# Group 7 - A02: Timer0 fast PWM 976.6 Hz on OC0A (PD6) / OC0B (PD5)\r\n");

    for (;;) {
        uint16_t a    = adc_read();                               /* 0..1023 */
        uint8_t  pct  = (uint8_t)(((uint32_t)a * 100UL + 511UL) / 1023UL); /* 0..100 */
        uint8_t  duty = (uint8_t)(((uint16_t)pct * 255U + 50U) / 100U);    /* 0..255 */

        pwm_set(duty);

        uart_puts("pot adc="); uart_put_u16(a, 4);
        uart_puts("  duty=");  uart_put_u16(pct, 3);
        uart_puts("%  OCR0A="); uart_put_u16(duty, 3);
        uart_puts("\r\n");

        _delay_ms(250);
    }
}
