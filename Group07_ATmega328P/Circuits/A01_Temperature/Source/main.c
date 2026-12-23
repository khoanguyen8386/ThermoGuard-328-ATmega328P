/*
 * A01_Temperature - main.c
 * A01: 10-bit ADC (two channels) + USART0 serial logging
 *         NTC thermistor temperature measurement with the Beta equation
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PC0 / A0 / 23  ADC0: NTC divider  (+5V -- 10k fixed -- node -- NTC 10k -- GND)
 *   PC1 / A1 / 24  ADC1: potentiometer wiper (pot ends on +5V and GND)
 *   PD1 / D1 / 3   TXD  -> serial monitor / terminal RX   (9600 8N1)
 *   PD0 / D0 / 2   RXD  <- serial terminal TX (not used in this demo)
 *   AVCC (pin 20) must be tied to +5V: it is the ADC reference (REFS0 = 1)
 *
 * NTC model (matches the SimulIDE thermistor defaults): R25 = 10 kohm, B = 3455 K
 * For a real 10k NTC with another B value, change NTC_BETA only.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <util/delay.h>
#include <math.h>
#include <stdint.h>

#define BAUD        9600UL
#define UBRR_VALUE  ((F_CPU / (16UL * BAUD)) - 1)   /* = 103 at 16 MHz, error 0.2 % */

#define R_FIXED     10000.0f   /* ohm, upper divider resistor          */
#define NTC_R25     10000.0f   /* ohm, NTC resistance at 25 C          */
#define NTC_BETA    3455.0f    /* K, Beta constant                     */
#define T0_KELVIN   298.15f    /* 25 C in kelvin                       */
#define ADC_SAMPLES 16         /* averaging to reduce noise            */

/* ---------------- USART0 ---------------- */
static void uart_init(void)
{
    UBRR0H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR0L = (uint8_t)(UBRR_VALUE);
    UCSR0A = 0;                                    /* normal speed (U2X0 = 0) */
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);          /* enable receiver + transmitter */
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);        /* 8 data bits, no parity, 1 stop */
}

static void uart_putc(char c)
{
    while (!(UCSR0A & (1 << UDRE0))) { }           /* wait for empty data register */
    UDR0 = (uint8_t)c;
}

static void uart_puts(const char *s)
{
    while (*s) uart_putc(*s++);
}

/* Print an unsigned number with at least 'width' digits (leading zeros) */
static void uart_put_u32(uint32_t v, uint8_t width)
{
    char buf[10];
    uint8_t i = 0;
    do { buf[i++] = (char)('0' + (v % 10)); v /= 10; } while (v && i < 10);
    while (i < width && i < 10) buf[i++] = '0';
    while (i) uart_putc(buf[--i]);
}

/* Print a signed value stored in tenths (e.g. 253 -> "25.3", -45 -> "-4.5") */
static void uart_put_x10(int16_t v)
{
    if (v < 0) { uart_putc('-'); v = (int16_t)-v; }
    uart_put_u32((uint32_t)(v / 10), 1);
    uart_putc('.');
    uart_putc((char)('0' + (v % 10)));
}

/* ---------------- ADC ---------------- */
static void adc_init(void)
{
    ADMUX  = (1 << REFS0);                         /* Vref = AVCC, right adjusted, ch 0 */
    ADCSRA = (1 << ADEN)                           /* ADC enable                         */
           | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); /* 16 MHz / 128 = 125 kHz       */
    DIDR0  = (1 << ADC0D) | (1 << ADC1D);          /* disable digital input on PC0, PC1  */
}

static uint16_t adc_read_once(uint8_t ch)
{
    ADMUX = (uint8_t)((ADMUX & 0xF0) | (ch & 0x0F)); /* select channel, keep REFS bits */
    ADCSRA |= (1 << ADSC);                          /* start conversion               */
    while (ADCSRA & (1 << ADSC)) { }                /* ~104 us per conversion         */
    return ADC;                                     /* reads ADCL then ADCH           */
}

static uint16_t adc_read_avg(uint8_t ch)
{
    uint16_t sum = 0;                               /* 16 x 1023 = 16368, fits 16 bits */
    adc_read_once(ch);                              /* discard first after mux change */
    for (uint8_t i = 0; i < ADC_SAMPLES; i++) sum += adc_read_once(ch);
    return (uint16_t)((sum + ADC_SAMPLES / 2) / ADC_SAMPLES);
}

/* ---------------- NTC conversion ---------------- */
/* ADC = 1024 * Rntc / (Rfixed + Rntc)  ->  Rntc = Rfixed * ADC / (1024 - ADC)
 * The ADC truncates, so the true input lies in [ADC, ADC+1): using ADC + 0.5
 * (centre of the quantisation step) removes the systematic +0.1 C bias.     */
static float ntc_resistance(uint16_t adc)
{
    float a = (float)adc + 0.5f;
    return R_FIXED * a / (1024.0f - a);
}

/* Beta equation: 1/T = 1/T0 + ln(R/R25)/B   (T in kelvin). Returns tenths of C. */
static int16_t ntc_temp_x10(uint16_t adc)
{
    float r  = ntc_resistance(adc);
    float tk = 1.0f / ((1.0f / T0_KELVIN) + logf(r / NTC_R25) / NTC_BETA);
    float tc = tk - 273.15f;
    return (int16_t)(tc * 10.0f + (tc >= 0.0f ? 0.5f : -0.5f));
}

int main(void)
{
    uart_init();
    adc_init();

    uart_puts("\r\n# Group 7 - A01: ADC + USART (ATmega328P @ 16 MHz)\r\n");
    uart_puts("# ch0 = NTC 10k/B3455 divider, ch1 = potentiometer, Vref = AVCC = 5.00 V\r\n");

    for (;;) {
        uint16_t a0 = adc_read_avg(0);
        uint16_t a1 = adc_read_avg(1);
        uint16_t mv0 = (uint16_t)(((uint32_t)a0 * 5000UL) / 1024UL);
        uint16_t mv1 = (uint16_t)(((uint32_t)a1 * 5000UL) / 1024UL);

        uart_puts("NTC adc=");  uart_put_u32(a0, 4);
        uart_puts(" V=");       uart_put_u32(mv0, 4); uart_puts("mV");

        if (a0 < 10) {
            uart_puts(" SENSOR SHORT");             /* NTC shorted -> node near 0 V */
        } else if (a0 > 1013) {
            uart_puts(" SENSOR OPEN");              /* NTC missing -> node near 5 V */
        } else {
            uart_puts(" R=");   uart_put_u32((uint32_t)(ntc_resistance(a0) + 0.5f), 1);
            uart_puts("ohm T="); uart_put_x10(ntc_temp_x10(a0)); uart_puts("C");
        }

        uart_puts(" | POT adc="); uart_put_u32(a1, 4);
        uart_puts(" V=");         uart_put_u32(mv1, 4); uart_puts("mV\r\n");

        _delay_ms(500);
    }
}
