/*
 * B05_LCD_Timer - main.c
 * B05: Timer1 CTC interrupt (10 ms system tick) + HD44780 16x2 LCD (4-bit)
 *         -> an uptime clock that keeps time without any _delay_ms in the timing path
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 *
 * Pins (MCU pin / UNO label / PDIP-28 pin):
 *   PD4 / D4 / 6    LCD RS
 *   PD7 / D7 / 13   LCD E
 *   PC2 / A2 / 25   LCD D4      PC3 / A3 / 26  LCD D5
 *   PC4 / A4 / 27   LCD D6      PC5 / A5 / 28  LCD D7
 *   LCD RW -> GND (write only), LCD VSS -> GND, VDD -> +5V (if the model shows them)
 *   PB5 / D13 / 19  heartbeat LED toggled inside the timer ISR (1 Hz blink)
 *
 * Timer1: CTC mode 4, prescaler 64, OCR1A = 2499
 *   f = 16 MHz / (64 * (2499 + 1)) = 100 Hz  ->  one interrupt every 10.000 ms
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <util/atomic.h>
#include <stdint.h>

#define LCD_RS        PD4
#define LCD_E         PD7
#define LCD_DATA_MASK 0x3C      /* PC2..PC5 carry D4..D7 */
#define LED_HB        PB5

static volatile uint32_t g_ticks   = 0;   /* 10 ms ticks since reset   */
static volatile uint32_t g_seconds = 0;   /* whole seconds since reset */
static volatile uint8_t  g_sec_flag = 0;  /* set once per second       */

/* ---------------- HD44780 LCD, 4-bit, write-only ---------------- */
static void lcd_nibble(uint8_t n)
{
    PORTC = (uint8_t)((PORTC & ~LCD_DATA_MASK) | ((n & 0x0F) << 2));
    PORTD |= (1 << LCD_E);                 /* E high >= 450 ns */
    _delay_us(1);
    PORTD &= (uint8_t)~(1 << LCD_E);       /* data latched on falling edge */
    _delay_us(1);
}

static void lcd_write(uint8_t v, uint8_t is_data)
{
    if (is_data) PORTD |= (1 << LCD_RS);
    else         PORTD &= (uint8_t)~(1 << LCD_RS);
    lcd_nibble(v >> 4);                    /* high nibble first */
    lcd_nibble(v);
    _delay_us(50);                         /* most commands need 37 us */
}

static void lcd_cmd(uint8_t c)
{
    lcd_write(c, 0);
    if (c <= 0x03) _delay_ms(2);           /* clear / home need 1.52 ms */
}

static void lcd_putc(char c) { lcd_write((uint8_t)c, 1); }
static void lcd_puts(const char *s) { while (*s) lcd_putc(*s++); }

static void lcd_goto(uint8_t col, uint8_t row)
{
    lcd_cmd((uint8_t)(0x80 | ((row ? 0x40 : 0x00) + col)));   /* set DDRAM address */
}

static void lcd_init(void)
{
    DDRC  |= LCD_DATA_MASK;
    DDRD  |= (1 << LCD_RS) | (1 << LCD_E);
    PORTD &= (uint8_t)~((1 << LCD_RS) | (1 << LCD_E));
    _delay_ms(50);                         /* > 40 ms after power-up */
    lcd_nibble(0x03); _delay_ms(5);        /* "function set 8-bit" x3 = reset */
    lcd_nibble(0x03); _delay_us(150);
    lcd_nibble(0x03); _delay_us(150);
    lcd_nibble(0x02); _delay_us(150);      /* switch to 4-bit interface */
    lcd_cmd(0x28);                         /* 4-bit, 2 lines, 5x8 font */
    lcd_cmd(0x08);                         /* display off              */
    lcd_cmd(0x01);                         /* clear                    */
    lcd_cmd(0x06);                         /* entry mode: increment    */
    lcd_cmd(0x0C);                         /* display on, cursor off   */
}

/* write 'v' as exactly 'width' decimal digits with leading zeros */
static void lcd_put_dec(uint32_t v, uint8_t width)
{
    char buf[10];
    uint8_t i = 0;
    while (i < width && i < 10) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i) lcd_putc(buf[--i]);
}

/* ---------------- Timer1 10 ms tick ---------------- */
static void timer1_init(void)
{
    TCCR1A = 0;                                         /* no PWM, OC1A/B disconnected */
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);  /* CTC (TOP = OCR1A), clk/64   */
    OCR1A  = 2499;                                      /* 2500 counts = 10 ms         */
    TCNT1  = 0;
    TIMSK1 = (1 << OCIE1A);                             /* compare-match A interrupt   */
}

ISR(TIMER1_COMPA_vect)
{
    static uint8_t sub = 0;
    g_ticks++;
    if (++sub >= 100) {            /* 100 x 10 ms = 1 s */
        sub = 0;
        g_seconds++;
        g_sec_flag = 1;
    }
    if (sub == 0 || sub == 50) {   /* toggle every 0.5 s -> 1 Hz blink */
        PINB = (1 << LED_HB);
    }
}

int main(void)
{
    DDRB |= (1 << LED_HB);
    lcd_init();
    timer1_init();
    sei();

    lcd_goto(0, 0); lcd_puts("Uptime 00:00:00");
    lcd_goto(0, 1); lcd_puts("Ticks 0000000000");

    for (;;) {
        if (g_sec_flag) {
            uint32_t sec, ticks;
            ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {      /* 32-bit copy must not be torn */
                g_sec_flag = 0;
                sec   = g_seconds;
                ticks = g_ticks;
            }
            uint8_t hh = (uint8_t)((sec / 3600UL) % 100UL);
            uint8_t mm = (uint8_t)((sec / 60UL) % 60UL);
            uint8_t ss = (uint8_t)(sec % 60UL);

            lcd_goto(7, 0);
            lcd_put_dec(hh, 2); lcd_putc(':');
            lcd_put_dec(mm, 2); lcd_putc(':');
            lcd_put_dec(ss, 2);
            lcd_goto(6, 1);
            lcd_put_dec(ticks, 10);
        }
    }
}
