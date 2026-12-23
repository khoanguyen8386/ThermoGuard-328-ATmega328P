/*
 * A03_ThermoGuard - main.c
 * ThermoGuard-328: temperature-adaptive fan controller with over-temperature
 * alarm, persistent event log (EEPROM), serial data logging and watchdog recovery
 *
 * Group 7 - Arduino UNO Rev3 / ATmega328P, F_CPU = 16 MHz
 * Peripherals used: GPIO, ADC (2 ch), Timer0 fast PWM, Timer1 CTC interrupt,
 *                   INT0 + INT1 external interrupts, USART0 (TX + RX),
 *                   EEPROM (register level), watchdog timer, HD44780 LCD (GPIO)
 *
 * Pin map (MCU pin / UNO label / PDIP-28 pin):
 *   PD0 / D0 / 2    RXD   <- serial terminal (commands)
 *   PD1 / D1 / 3    TXD   -> serial terminal (CSV log, 9600 8N1)
 *   PD2 / D2 / 4    MODE button (INT0, to GND, internal pull-up)
 *   PD3 / D3 / 5    ACK  button (INT1, to GND, internal pull-up)
 *   PD4 / D4 / 6    LCD RS
 *   PD6 / D6 / 12   OC0A fan PWM -> 100R -> N-MOSFET gate (10k to GND); motor on drain
 *   PD7 / D7 / 13   LCD E
 *   PB0 / D8 / 14   green LED  (NORMAL)
 *   PB1 / D9 / 15   yellow LED (WARN = above setpoint, cooling)
 *   PB2 / D10 / 16  red LED    (ALARM)
 *   PB3 / D11 / 17  buzzer
 *   PB5 / D13 / 19  heartbeat LED (toggled by the Timer1 ISR)
 *   PC0 / A0 / 23   ADC0 NTC divider: +5V - 10k - node - NTC(10k, B3455) - GND
 *   PC1 / A1 / 24   ADC1 setpoint potentiometer (20.0 .. 40.0 C)
 *   PC2..PC5 / A2..A5 / 25..28  LCD D4..D7
 *   VCC (7) and AVCC (20) -> +5V, GND (8, 22) -> 0V
 *
 * Serial commands (type one character): ? help, s status, m mode, a ack,
 *                                       c clear stored stats, h hang test (WDT)
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <util/delay.h>
#include <util/atomic.h>
#include <math.h>
#include <stdint.h>

/* ======================= configuration ======================= */
#define BAUD              9600UL
#define UBRR_VALUE        ((F_CPU / (16UL * BAUD)) - 1)

#define R_FIXED           10000.0f   /* ohm */
#define NTC_R25           10000.0f   /* ohm */
#define NTC_BETA          3455.0f    /* K (SimulIDE default) */
#define T0_KELVIN         298.15f

#define SET_MIN_X10       200        /* setpoint range 20.0 C ...   */
#define SET_SPAN_X10      200        /* ... to 40.0 C               */
#define HYST_X10          10         /* fan stops 1.0 C below setpoint */
#define PROP_BAND_X10     100        /* 30 % -> 100 % over 10.0 C   */
#define ALARM_MARGIN_X10  50         /* alarm at setpoint + 5.0 C   */
#define FAN_MIN_PCT       30
#define ADC_SHORT         10         /* below -> sensor shorted     */
#define ADC_OPEN          1013       /* above -> sensor open        */
#define DEBOUNCE_TICKS    20         /* 20 x 10 ms = 200 ms         */
#define TMAX_NONE         (-32768)

/* pins */
#define BTN_MODE  PD2
#define BTN_ACK   PD3
#define LCD_RS    PD4
#define FAN_PWM   PD6
#define LCD_E     PD7
#define LED_G     PB0
#define LED_Y     PB1
#define LED_R     PB2
#define BUZZER    PB3
#define LED_HB    PB5
#define LCD_DATA_MASK 0x3C          /* PC2..PC5 */

/* EEPROM map */
#define EE_MAGIC_ADDR   0
#define EE_TMAX_ADDR    1           /* int16, low byte first */
#define EE_ALARMS_ADDR  3           /* uint8 */
#define EE_MAGIC        0x47        /* 'G' for Group 7 */

enum { MODE_AUTO = 0, MODE_MANUAL = 1 };
enum { ST_NORMAL = 0, ST_WARN, ST_ALARM, ST_FAULT };

typedef struct {
    uint16_t adc_ntc, adc_set;
    int16_t  temp_x10, set_x10;
    int16_t  tmax_x10, tmax_saved_x10;
    uint8_t  duty_pct, mode, state, fan_on;
    uint8_t  alarm_latched, alarm_acked, alarm_count;
} sys_t;

static sys_t s;

static volatile uint32_t g_ticks = 0;
static volatile uint32_t g_last_mode_tick = 0, g_last_ack_tick = 0;
static volatile uint8_t  g_mode_req = 0, g_ack_req = 0;

/* ======================= small helpers ======================= */
static uint32_t ticks_now(void)
{
    uint32_t t;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { t = g_ticks; }
    return t;
}

/* Right-align a tenths value into dst (width chars, no terminator). "--.-" if none. */
static void fmt_x10(char *dst, int16_t v, uint8_t width)
{
    char tmp[8];
    uint8_t n = 0, neg = 0;
    if (v == TMAX_NONE) { tmp[n++] = '-'; tmp[n++] = '.'; tmp[n++] = '-'; tmp[n++] = '-'; }
    else {
        if (v < 0) { neg = 1; v = (int16_t)-v; }
        tmp[n++] = (char)('0' + v % 10);  v /= 10;   /* reversed */
        tmp[n++] = '.';
        do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 7);
        if (neg) tmp[n++] = '-';
    }
    for (uint8_t i = 0; i < width; i++) dst[i] = ' ';
    for (uint8_t i = 0; i < n && i < width; i++) dst[width - 1 - i] = tmp[i];
}

static void fmt_u16(char *dst, uint16_t v, uint8_t width)   /* right aligned */
{
    for (uint8_t i = 0; i < width; i++) dst[i] = ' ';
    uint8_t i = width;
    do { dst[--i] = (char)('0' + v % 10); v /= 10; } while (v && i);
}

/* ======================= USART0 ======================= */
static void uart_init(void)
{
    UBRR0H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR0L = (uint8_t)UBRR_VALUE;
    UCSR0A = 0;
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);       /* 8N1 */
}

static void uart_putc(char c)
{
    while (!(UCSR0A & (1 << UDRE0))) { }
    UDR0 = (uint8_t)c;
}

static void uart_puts(const char *str) { while (*str) uart_putc(*str++); }

static void uart_put_u16(uint16_t v)
{
    char b[5]; fmt_u16(b, v, 5);
    for (uint8_t i = 0; i < 5; i++) if (b[i] != ' ') uart_putc(b[i]);
}

static void uart_put_x10(int16_t v)
{
    char b[7]; fmt_x10(b, v, 7);
    for (uint8_t i = 0; i < 7; i++) if (b[i] != ' ') uart_putc(b[i]);
}

static int16_t uart_getc_nb(void)                 /* -1 if nothing received */
{
    if (UCSR0A & (1 << RXC0)) return (int16_t)UDR0;
    return -1;
}

/* ======================= ADC ======================= */
static void adc_init(void)
{
    ADMUX  = (1 << REFS0);                                   /* AVCC reference */
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); /* 125 kHz */
    DIDR0  = (1 << ADC0D) | (1 << ADC1D);
}

static uint16_t adc_read_avg(uint8_t ch)
{
    uint16_t sum = 0;
    ADMUX = (uint8_t)((ADMUX & 0xF0) | (ch & 0x0F));
    for (uint8_t i = 0; i < 17; i++) {                       /* 1 dummy + 16 samples */
        ADCSRA |= (1 << ADSC);
        while (ADCSRA & (1 << ADSC)) { }
        if (i) sum += ADC;
    }
    return (uint16_t)((sum + 8) / 16);
}

/* Rntc = Rfixed * ADC / (1024 - ADC), with ADC + 0.5 = centre of the quantisation
 * step; then the Beta equation 1/T = 1/T0 + ln(R/R25)/B. Returns tenths of C.   */
static int16_t ntc_temp_x10(uint16_t adc)
{
    float a  = (float)adc + 0.5f;
    float r  = R_FIXED * a / (1024.0f - a);
    float tk = 1.0f / ((1.0f / T0_KELVIN) + logf(r / NTC_R25) / NTC_BETA);
    float tc = tk - 273.15f;
    return (int16_t)(tc * 10.0f + (tc >= 0.0f ? 0.5f : -0.5f));
}

/* ======================= Timer0 PWM (fan) ======================= */
static void pwm_init(void)
{
    DDRD  |= (1 << FAN_PWM);
    PORTD &= (uint8_t)~(1 << FAN_PWM);
    TCCR0A = (1 << WGM01) | (1 << WGM00);         /* fast PWM 8-bit */
    TCCR0B = (1 << CS01) | (1 << CS00);           /* clk/64 -> 976.6 Hz */
}

static void fan_set_pct(uint8_t pct)
{
    if (pct > 100) pct = 100;
    if (pct == 0) {
        TCCR0A &= (uint8_t)~(1 << COM0A1);        /* disconnect: no 1/256 spike */
        PORTD  &= (uint8_t)~(1 << FAN_PWM);
    } else {
        OCR0A   = (uint8_t)(((uint16_t)pct * 255U + 50U) / 100U);
        TCCR0A |= (1 << COM0A1);
    }
}

/* ======================= Timer1 10 ms tick ======================= */
static void timer1_init(void)
{
    TCCR1A = 0;
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);   /* CTC, clk/64 */
    OCR1A  = 2499;                                       /* 100 Hz      */
    TIMSK1 = (1 << OCIE1A);
}

ISR(TIMER1_COMPA_vect)
{
    static uint8_t hb = 0;
    g_ticks++;
    if (++hb >= 50) { hb = 0; PINB = (1 << LED_HB); }   /* 1 Hz heartbeat */
}

/* ======================= buttons: INT0 / INT1 ======================= */
static void buttons_init(void)
{
    DDRD  &= (uint8_t)~((1 << BTN_MODE) | (1 << BTN_ACK));
    PORTD |= (1 << BTN_MODE) | (1 << BTN_ACK);           /* pull-ups */
    EICRA  = (1 << ISC11) | (1 << ISC01);                /* both falling edge */
    EIFR   = (1 << INTF1) | (1 << INTF0);
    EIMSK  = (1 << INT1) | (1 << INT0);
}

ISR(INT0_vect)
{
    if (g_ticks - g_last_mode_tick >= DEBOUNCE_TICKS) { g_last_mode_tick = g_ticks; g_mode_req = 1; }
}

ISR(INT1_vect)
{
    if (g_ticks - g_last_ack_tick >= DEBOUNCE_TICKS) { g_last_ack_tick = g_ticks; g_ack_req = 1; }
}

/* ======================= EEPROM (register level) ======================= */
static uint8_t ee_read(uint16_t addr)
{
    while (EECR & (1 << EEPE)) { }                /* wait for previous write */
    EEAR = addr;
    EECR |= (1 << EERE);
    return EEDR;
}

static void ee_write(uint16_t addr, uint8_t data)
{
    if (ee_read(addr) == data) return;            /* save wear: skip equal bytes */
    EEDR = data;                                  /* EEAR already set by ee_read */
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        EECR |= (1 << EEMPE);                     /* master write enable ...      */
        EECR |= (1 << EEPE);                      /* ... then write within 4 cycles */
    }
}

static void ee_save_tmax(void)
{
    ee_write(EE_TMAX_ADDR,     (uint8_t)((uint16_t)s.tmax_x10 & 0xFF));
    ee_write(EE_TMAX_ADDR + 1, (uint8_t)((uint16_t)s.tmax_x10 >> 8));
    s.tmax_saved_x10 = s.tmax_x10;
}

static void ee_load(void)
{
    if (ee_read(EE_MAGIC_ADDR) != EE_MAGIC) {     /* blank or foreign EEPROM */
        s.tmax_x10 = TMAX_NONE;
        s.alarm_count = 0;
        ee_save_tmax();
        ee_write(EE_ALARMS_ADDR, 0);
        ee_write(EE_MAGIC_ADDR, EE_MAGIC);
    } else {
        s.tmax_x10 = (int16_t)((uint16_t)ee_read(EE_TMAX_ADDR) |
                               ((uint16_t)ee_read(EE_TMAX_ADDR + 1) << 8));
        s.alarm_count = ee_read(EE_ALARMS_ADDR);
    }
    s.tmax_saved_x10 = s.tmax_x10;
}

/* ======================= HD44780 LCD ======================= */
static void lcd_nibble(uint8_t n)
{
    PORTC = (uint8_t)((PORTC & ~LCD_DATA_MASK) | ((n & 0x0F) << 2));
    PORTD |= (1 << LCD_E);
    _delay_us(1);
    PORTD &= (uint8_t)~(1 << LCD_E);
    _delay_us(1);
}

static void lcd_write(uint8_t v, uint8_t is_data)
{
    if (is_data) PORTD |= (1 << LCD_RS); else PORTD &= (uint8_t)~(1 << LCD_RS);
    lcd_nibble(v >> 4);
    lcd_nibble(v);
    _delay_us(50);
}

static void lcd_cmd(uint8_t c) { lcd_write(c, 0); if (c <= 0x03) _delay_ms(2); }

static void lcd_line(uint8_t row, const char *txt16)          /* exactly 16 chars */
{
    lcd_cmd(row ? 0xC0 : 0x80);
    for (uint8_t i = 0; i < 16; i++) lcd_write((uint8_t)txt16[i], 1);
}

static void lcd_init(void)
{
    DDRC  |= LCD_DATA_MASK;
    DDRD  |= (1 << LCD_RS) | (1 << LCD_E);
    PORTD &= (uint8_t)~((1 << LCD_RS) | (1 << LCD_E));
    _delay_ms(50);
    lcd_nibble(0x03); _delay_ms(5);
    lcd_nibble(0x03); _delay_us(150);
    lcd_nibble(0x03); _delay_us(150);
    lcd_nibble(0x02); _delay_us(150);
    lcd_cmd(0x28); lcd_cmd(0x08); lcd_cmd(0x01); lcd_cmd(0x06); lcd_cmd(0x0C);
}

/* ======================= application ======================= */
static const char *state_name(uint8_t st)
{
    switch (st) {
        case ST_NORMAL: return "NORM";
        case ST_WARN:   return "WARN";
        case ST_ALARM:  return s.alarm_acked ? "ACK " : "ALRM";
        default:        return "FLT ";
    }
}

static void control_step(void)
{
    uint8_t alarm_cond;

    s.adc_ntc = adc_read_avg(0);
    s.adc_set = adc_read_avg(1);
    if (s.mode == MODE_AUTO)        /* setpoint is frozen while in MANUAL */
        s.set_x10 = (int16_t)(SET_MIN_X10 +
                    (int16_t)(((uint32_t)s.adc_set * SET_SPAN_X10 + 511UL) / 1023UL));

    /* 1) sensor plausibility: fail safe = full cooling */
    if (s.adc_ntc < ADC_SHORT || s.adc_ntc > ADC_OPEN) {
        s.state = ST_FAULT;
        s.duty_pct = 100;
        fan_set_pct(100);
        return;
    }
    s.temp_x10 = ntc_temp_x10(s.adc_ntc);

    /* 2) peak temperature, written to EEPROM in 0.5 C steps to limit wear */
    if (s.tmax_x10 == TMAX_NONE || s.temp_x10 > s.tmax_x10) {
        s.tmax_x10 = s.temp_x10;
        if (s.tmax_saved_x10 == TMAX_NONE || s.tmax_x10 - s.tmax_saved_x10 >= 5) ee_save_tmax();
    }

    /* 3) latched alarm: stays until acknowledged AND the condition is gone */
    alarm_cond = (uint8_t)(s.temp_x10 >= s.set_x10 + ALARM_MARGIN_X10);
    if (alarm_cond && !s.alarm_latched) {
        s.alarm_latched = 1;
        s.alarm_acked = 0;
        if (s.alarm_count < 255) s.alarm_count++;
        ee_write(EE_ALARMS_ADDR, s.alarm_count);
        uart_puts("# EVENT ALARM T="); uart_put_x10(s.temp_x10);
        uart_puts(" count="); uart_put_u16(s.alarm_count); uart_puts("\r\n");
    }
    if (s.alarm_latched && s.alarm_acked && !alarm_cond) {
        s.alarm_latched = 0;
        uart_puts("# EVENT ALARM CLEARED\r\n");
    }

    /* 4) fan on/off with 1.0 C hysteresis */
    if (!s.fan_on && s.temp_x10 >= s.set_x10)                 s.fan_on = 1;
    else if (s.fan_on && s.temp_x10 < s.set_x10 - HYST_X10)   s.fan_on = 0;

    /* 5) fan duty */
    if (alarm_cond) {
        s.duty_pct = 100;                                     /* safety override */
    } else if (s.mode == MODE_MANUAL) {
        s.duty_pct = (uint8_t)(((uint32_t)s.adc_set * 100UL + 511UL) / 1023UL);
    } else if (s.fan_on) {
        int16_t err = (int16_t)(s.temp_x10 - s.set_x10);
        if (err < 0) err = 0;
        int16_t d = (int16_t)(FAN_MIN_PCT + ((int32_t)err * (100 - FAN_MIN_PCT)) / PROP_BAND_X10);
        s.duty_pct = (uint8_t)(d > 100 ? 100 : d);
    } else {
        s.duty_pct = 0;
    }
    fan_set_pct(s.duty_pct);

    /* 6) state for LEDs / LCD / log */
    if (s.alarm_latched)                s.state = ST_ALARM;
    else if (s.temp_x10 >= s.set_x10)   s.state = ST_WARN;
    else                                s.state = ST_NORMAL;
}

static void outputs_update(uint8_t blink)
{
    uint8_t g = 0, y = 0, r = 0, bz = 0;
    switch (s.state) {
        case ST_NORMAL: g = 1; break;
        case ST_WARN:   y = 1; break;
        case ST_ALARM:  r = s.alarm_acked ? 1 : blink; bz = s.alarm_acked ? 0 : blink; break;
        default:        y = blink; r = (uint8_t)!blink; bz = blink; break;   /* FAULT */
    }
    uint8_t out = (uint8_t)((g << LED_G) | (y << LED_Y) | (r << LED_R) | (bz << BUZZER));
    const uint8_t mask = (1 << LED_G) | (1 << LED_Y) | (1 << LED_R) | (1 << BUZZER);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {          /* ISR toggles PB5 in the same port */
        PORTB = (uint8_t)((PORTB & ~mask) | out);
    }
}

static void lcd_update(void)
{
    char l1[16], l2[16];
    uint8_t i;

    if (s.state == ST_FAULT) {
        const char *m = (s.adc_ntc < ADC_SHORT) ? "SENSOR SHORT    " : "SENSOR OPEN     ";
        for (i = 0; i < 16; i++) l1[i] = m[i];
    } else {                                      /* "T: 27.3C S:30.0C" */
        l1[0] = 'T'; l1[1] = ':';
        fmt_x10(&l1[2], s.temp_x10, 5);
        l1[7] = 'C'; l1[8] = ' '; l1[9] = 'S'; l1[10] = ':';
        fmt_x10(&l1[11], s.set_x10, 4);
        l1[15] = 'C';
    }
    /* "AUTO F: 45% NORM" */
    const char *md = (s.mode == MODE_AUTO) ? "AUTO" : "MAN ";
    for (i = 0; i < 4; i++) l2[i] = md[i];
    l2[4] = ' '; l2[5] = 'F'; l2[6] = ':';
    fmt_u16(&l2[7], s.duty_pct, 3);
    l2[10] = '%'; l2[11] = ' ';
    const char *st = state_name(s.state);
    for (i = 0; i < 4; i++) l2[12 + i] = st[i];

    lcd_line(0, l1);
    lcd_line(1, l2);
}

static void log_csv(uint32_t t_s)
{
    uart_put_u16((uint16_t)t_s);           uart_putc(',');
    if (s.state == ST_FAULT) uart_puts("NA"); else uart_put_x10(s.temp_x10);
    uart_putc(',');
    uart_put_x10(s.set_x10);               uart_putc(',');
    uart_put_u16(s.duty_pct);              uart_putc(',');
    uart_puts(s.mode == MODE_AUTO ? "AUTO" : "MAN");  uart_putc(',');
    const char *st = state_name(s.state);
    for (uint8_t i = 0; i < 4 && st[i] != ' '; i++) uart_putc(st[i]);
    uart_putc(',');
    uart_put_u16(s.adc_ntc);               uart_putc(',');
    uart_put_u16(s.adc_set);               uart_puts("\r\n");
}

static void print_stats(void)
{
    uart_puts("# stored Tmax="); uart_put_x10(s.tmax_x10);
    uart_puts(" C, alarms="); uart_put_u16(s.alarm_count); uart_puts("\r\n");
}

static void boot_report(uint8_t mcusr)
{
    uart_puts("\r\n# ThermoGuard-328 v1.0 - Group 7 (ATmega328P @ 16 MHz)\r\n# reset cause:");
    if (mcusr & (1 << PORF))  uart_puts(" POWER-ON");
    if (mcusr & (1 << EXTRF)) uart_puts(" EXTERNAL");
    if (mcusr & (1 << BORF))  uart_puts(" BROWN-OUT");
    if (mcusr & (1 << WDRF))  uart_puts(" WATCHDOG");
    if (!(mcusr & 0x0F))      uart_puts(" none flagged");
    uart_puts("\r\n");
    print_stats();
    uart_puts("time_s,temp_C,set_C,duty_pct,mode,state,adc_ntc,adc_set\r\n");
}

static void handle_command(int16_t c)
{
    switch (c) {
        case '?': uart_puts("# cmds: s=status m=mode a=ack c=clear h=hang(WDT test)\r\n"); break;
        case 's': case 'S': print_stats(); break;
        case 'm': case 'M': g_mode_req = 1; break;
        case 'a': case 'A': g_ack_req = 1; break;
        case 'c': case 'C':
            s.tmax_x10 = TMAX_NONE; s.alarm_count = 0;
            ee_save_tmax(); ee_write(EE_ALARMS_ADDR, 0);
            uart_puts("# stats cleared\r\n");
            break;
        case 'h': case 'H':
            uart_puts("# HANG TEST: main loop stopped, watchdog reset expected in ~1 s\r\n");
            while (!(UCSR0A & (1 << TXC0))) { }   /* let the message leave */
            cli();
            for (;;) { }                          /* no wdt_reset() any more */
        default: break;
    }
}

int main(void)
{
    /* Keep the reset cause, then stop a watchdog left running by a WDT reset */
    uint8_t mcusr = MCUSR;
    MCUSR = 0;
    wdt_disable();

    DDRB |= (1 << LED_G) | (1 << LED_Y) | (1 << LED_R) | (1 << BUZZER) | (1 << LED_HB);
    uart_init();
    adc_init();
    pwm_init();
    timer1_init();
    buttons_init();
    lcd_init();
    ee_load();
    s.mode = MODE_AUTO;
    s.set_x10 = SET_MIN_X10;

    boot_report(mcusr);
    {
        char l2[16] = {'T','m','a','x',' ',' ',' ',' ',' ',' ','A','l',':',' ',' ',' '};
        fmt_x10(&l2[4], s.tmax_x10, 5);
        fmt_u16(&l2[13], s.alarm_count, 3);
        lcd_line(0, "ThermoGuard-328 ");
        lcd_line(1, l2);
    }
    sei();
    _delay_ms(1500);                                  /* splash screen */

    wdt_enable(WDTO_1S);                              /* WDE + WDP2:WDP1 -> ~1 s */

    uint32_t t_ctrl = ticks_now(), t_blink = t_ctrl, t_lcd = t_ctrl, t_log = t_ctrl;
    uint8_t blink = 0;
    control_step();

    for (;;) {
        wdt_reset();                                  /* "I am alive" */
        uint32_t now = ticks_now();

        if (g_mode_req) {
            g_mode_req = 0;
            s.mode = (s.mode == MODE_AUTO) ? MODE_MANUAL : MODE_AUTO;
            uart_puts(s.mode == MODE_AUTO ? "# EVENT MODE=AUTO\r\n" : "# EVENT MODE=MANUAL\r\n");
        }
        if (g_ack_req) {
            g_ack_req = 0;
            if (s.alarm_latched && !s.alarm_acked) {
                s.alarm_acked = 1;
                uart_puts("# EVENT ACK\r\n");
            }
        }
        int16_t c = uart_getc_nb();
        if (c >= 0) handle_command(c);

        if (now - t_ctrl  >= 10)  { t_ctrl  += 10;  control_step(); }              /* 100 ms */
        if (now - t_blink >= 25)  { t_blink += 25;  blink ^= 1; outputs_update(blink); } /* 2 Hz */
        if (now - t_lcd   >= 50)  { t_lcd   += 50;  lcd_update(); }                /* 500 ms */
        if (now - t_log   >= 100) { t_log   += 100; log_csv(now / 100UL); }        /* 1 s */
    }
}
