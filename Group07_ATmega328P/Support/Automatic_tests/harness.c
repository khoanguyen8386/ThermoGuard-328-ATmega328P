/*
 * simavr test harness for the Group 7 firmware (ATmega328P @ 16 MHz)
 * Drives ADC voltages, buttons and UART input; captures UART output,
 * HD44780 LCD contents (simavr hd44780 part), PORTB LEDs and PWM on PD6.
 * Usage: harness <B01|B03|B05|A01|A02|A03> <firmware.hex>   (B02 uses the B01 test)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sim_avr.h"
#include "sim_elf.h"
#include "avr_ioport.h"
#include "avr_adc.h"
#include "avr_uart.h"
#include "parts/hd44780.h"
#include "sim_hex.h"

static avr_t *avr;
static hd44780_t lcd;
static char uart_buf[200000];
static size_t uart_len = 0;
static int fails = 0, checks = 0;

/* PWM capture on PD6 */
static uint64_t pd6_last_rise = 0, pd6_last_fall = 0, pd6_period = 0, pd6_high = 0;
static int pd6_level = 0;
static uint64_t pd6_last_edge = 0;

static void uart_hook(struct avr_irq_t *irq, uint32_t v, void *p)
{
    (void)irq; (void)p;
    if (uart_len < sizeof(uart_buf) - 1) uart_buf[uart_len++] = (char)v;
    uart_buf[uart_len] = 0;
}

static void pd6_hook(struct avr_irq_t *irq, uint32_t v, void *p)
{
    (void)irq; (void)p;
    uint64_t c = avr->cycle;
    if (v && !pd6_level) {
        if (pd6_last_rise) pd6_period = c - pd6_last_rise;
        pd6_last_rise = c;
    } else if (!v && pd6_level) {
        pd6_last_fall = c;
        pd6_high = c - pd6_last_rise;
    }
    pd6_level = v ? 1 : 0; pd6_last_edge = c;
}

static void run_ms(double ms)
{
    uint64_t target = avr->cycle + (uint64_t)(ms * 16000.0);
    while (avr->cycle < target) {
        int st = avr_run(avr);
        if (st == cpu_Done || st == cpu_Crashed) { printf("!! CPU stopped (%d)\n", st); exit(2); }
    }
}

static void set_adc_mv(int ch, double mv)
{
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_ADC_GETIRQ, ADC_IRQ_ADC0 + ch), (uint32_t)(mv + 0.5));
}

/* NTC 10k / B3455 in the low side of a 10k divider from 5 V */
static double ntc_mv(double tc)
{
    double r = 10000.0 * exp(3455.0 * (1.0 / (tc + 273.15) - 1.0 / 298.15));
    return 5000.0 * r / (10000.0 + r);
}

static void press(char port, int pin)
{
    avr_irq_t *irq = avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ(port), pin);
    avr_raise_irq(irq, 0);
    run_ms(60);
    avr_raise_irq(irq, 1);
    run_ms(60);
}

static void send_char(char c)
{
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT), (uint8_t)c);
}

static void lcd_text(char *l1, char *l2)
{
    for (int i = 0; i < 16; i++) {
        l1[i] = lcd.vram[i] ? (char)lcd.vram[i] : ' ';
        l2[i] = lcd.vram[0x40 + i] ? (char)lcd.vram[0x40 + i] : ' ';
    }
    l1[16] = l2[16] = 0;
}

static uint8_t portb(void) { return avr->data[0x25]; }

static void check(int cond, const char *what)
{
    checks++;
    if (!cond) fails++;
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", what);
}

static const char *last_line(void)               /* last complete UART line */
{
    static char line[256];
    if (uart_len < 2) return "";
    int end = (int)uart_len - 1;
    while (end > 0 && (uart_buf[end] == '\n' || uart_buf[end] == '\r')) end--;
    int start = end;
    while (start > 0 && uart_buf[start - 1] != '\n') start--;
    int n = end - start + 1; if (n > 255) n = 255;
    memcpy(line, &uart_buf[start], n); line[n] = 0;
    return line;
}

/* OCR0A = 255 with OC0A connected: constant high output (datasheet, fast PWM mode).
 * simavr 1.6 never sets the pin when OCR0A = TOP, so this case is read from the registers. */
static int pd6_full(void)
{
    return avr->data[0x47] == 255 && (avr->data[0x44] & 0xC0) == 0x80;   /* OCR0A, COM0A1:0 = 2 */
}

/* duty in percent; a pin without an edge for 3 PWM periods is constant */
static double pd6_duty(void)
{
    if (avr->cycle - pd6_last_edge > 3 * 16384ULL) pd6_period = 0;
    if (pd6_full()) { pd6_period = 0; return 100.0; }
    return pd6_period ? 100.0 * (double)pd6_high / (double)pd6_period : (pd6_level ? 100.0 : 0.0);
}

static void show(const char *tag)
{
    double duty = pd6_duty();
    char l1[17], l2[17];
    lcd_text(l1, l2);
    printf("  %-28s LCD[%s|%s] PORTB=0x%02X PD6 duty=%5.1f%%%s f=%7.1fHz  UART: %s\n",
           tag, l1, l2, portb(),
           duty, pd6_full() ? " (registers)" : "",
           pd6_period ? 16e6 / (double)pd6_period : 0.0, last_line());
}

static void pwm_reset(void) { pd6_period = pd6_high = 0; pd6_last_rise = 0; }

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s B01 file.hex\n", argv[0]); return 1; }
    avr = avr_make_mcu_by_name("atmega328p");
    avr_init(avr);
    avr->frequency = 16000000;
    if (strstr(argv[2], ".hex")) {                 /* Intel HEX (e.g. assembler output) */
        uint32_t dsize = 0, start = 0;
        uint8_t *code = read_ihex_file(argv[2], &dsize, &start);
        if (!code) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
        avr_loadcode(avr, code, dsize, start);
        printf("Loaded %u bytes from HEX\n", dsize);
    } else {
        elf_firmware_t f; memset(&f, 0, sizeof f);
        if (elf_read_firmware(argv[2], &f)) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
        strcpy(f.mmcu, "atmega328p");
        f.frequency = 16000000;
        avr_load_firmware(avr, &f);
    }
    avr->vcc = avr->avcc = avr->aref = 5000;
    avr->log = 0;

    uint32_t fl = 0;
    avr_ioctl(avr, AVR_IOCTL_UART_GET_FLAGS('0'), &fl);
    fl &= ~AVR_UART_FLAG_STDIO;
    avr_ioctl(avr, AVR_IOCTL_UART_SET_FLAGS('0'), &fl);
    avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT), uart_hook, NULL);
    avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 6), pd6_hook, NULL);

    hd44780_init(avr, &lcd, 16, 2);
    for (int i = 0; i < 4; i++)
        avr_connect_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('C'), 2 + i), lcd.irq + IRQ_HD44780_D4 + i);
    avr_connect_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 4), lcd.irq + IRQ_HD44780_RS);
    avr_connect_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 7), lcd.irq + IRQ_HD44780_E);
    avr_raise_irq(lcd.irq + IRQ_HD44780_RW, 0);

    /* buttons released (pulled high) */
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 2), 1);
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 3), 1);
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('B'), 4), 1);

    const char *demo = argv[1];
    char l1[17], l2[17];

    if (!strcmp(demo, "B01")) {
        /* sample PORTB every 1 ms for 5.5 s; report the LED sequence and heartbeat period */
        uint8_t prev = 0xFF; double t_last_status = 0, t_last_hb = -1; int hb_edges = 0; double hb_sum = 0;
        double durs[16]; uint8_t pats[16]; int nd = 0;
        for (int ms = 0; ms <= 5500; ms++) {
            uint8_t pb = portb();
            if (prev != 0xFF && ((pb ^ prev) & 0x07) && nd < 16) {
                durs[nd] = ms - t_last_status; pats[nd++] = prev & 0x07; t_last_status = ms;
            }
            if (prev != 0xFF && ((pb ^ prev) & 0x20)) {
                if (t_last_hb >= 0) { hb_sum += ms - t_last_hb; hb_edges++; }
                t_last_hb = ms;
            }
            if (prev == 0xFF) t_last_status = ms;
            prev = pb;
            run_ms(1.0);
        }
        for (int i = 1; i < nd; i++)
            printf("  status LEDs 0x%02X (%s) for %4.0f ms\n", pats[i],
                   pats[i] == 1 ? "green" : pats[i] == 2 ? "yellow" : pats[i] == 4 ? "red" : "?", durs[i]);
        printf("  heartbeat toggles: %d, mean interval %.1f ms\n", hb_edges, hb_edges ? hb_sum / hb_edges : 0);
        int ok = 1;
        for (int i = 1; i < nd; i++) {
            double want = pats[i] == 2 ? 500 : 1000;
            if (fabs(durs[i] - want) > 2) ok = 0;
        }
        check(nd >= 4 && ok, "sequence green 1000 ms -> yellow 500 ms -> red 1000 ms (+/-2 ms)");
        check(hb_edges > 10 && fabs(hb_sum / hb_edges - 250) < 1.5, "heartbeat toggles every 250 ms");
    }
    else if (!strcmp(demo, "B03")) {
        run_ms(100);
        uint8_t pb0 = portb();
        press('D', 2); uint8_t pb1 = portb();
        check(((pb0 ^ pb1) & 0x02) != 0, "BTN1 (INT0, PD2) toggles yellow LED PB1");
        press('D', 2); uint8_t pb2 = portb();
        check(((pb1 ^ pb2) & 0x02) != 0, "second BTN1 press toggles it back");
        avr_irq_t *b2 = avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('D'), 3);
        avr_raise_irq(b2, 0); run_ms(50);
        check((portb() & 0x04) != 0, "BTN2 held (polled PD3) -> red LED on");
        avr_raise_irq(b2, 1); run_ms(50);
        check((portb() & 0x04) == 0, "BTN2 released -> red LED off");
        uint8_t pg = portb();
        press('B', 4);
        check(((pg ^ portb()) & 0x01) != 0, "BTN3 (PCINT4, PB4) toggles green LED PB0");
        int hb = 0; uint8_t last = portb() & 0x20;
        for (int i = 0; i < 300; i++) { run_ms(10); if ((portb() & 0x20) != last) { hb++; last = portb() & 0x20; } }
        check(hb >= 5 && hb <= 7, "heartbeat PB5 toggles about every 0.5 s");
    }
    else if (!strcmp(demo, "A01")) {
        double temps[] = {0, 10, 20, 25, 30, 40, 50, 60, 80, 100};
        set_adc_mv(1, 2500);
        printf("T_true_C, adc, T_measured_C, error_C\n");
        for (unsigned i = 0; i < sizeof temps / sizeof temps[0]; i++) {
            set_adc_mv(0, ntc_mv(temps[i]));
            run_ms(1100);
            const char *ln = last_line();
            const char *pa = strstr(ln, "adc="), *pt = strstr(ln, "T=");
            int adc = pa ? atoi(pa + 4) : -1;
            double tm = pt ? atof(pt + 2) : NAN;
            printf("%6.1f, %4d, %6.1f, %+5.1f   | %s\n", temps[i], adc, tm, tm - temps[i], ln);
            { double tol = temps[i] <= 80 ? 0.15 : 0.3; char m[64]; snprintf(m, sizeof m, "temperature within +/-%.2f C", tol); check(fabs(tm - temps[i]) <= tol + 1e-9, m); }
        }
        set_adc_mv(0, 5000); run_ms(1100);
        check(strstr(last_line(), "SENSOR OPEN") != NULL, "open sensor detected");
        set_adc_mv(0, 0); run_ms(1100);
        check(strstr(last_line(), "SENSOR SHORT") != NULL, "shorted sensor detected");
    }
    else if (!strcmp(demo, "A02")) {
        double pots[] = {0, 1250, 2500, 3750, 5000};
        for (unsigned i = 0; i < 5; i++) {
            set_adc_mv(1, pots[i]); pwm_reset(); run_ms(600);
            show("pot step");
            double expect = pots[i] / 50.0;
            double duty = pd6_duty();
            char msg[96]; snprintf(msg, sizeof msg, "PD6 duty %.1f%% ~ %.0f%% (+/-1.5)", duty, expect);
            check(fabs(duty - expect) <= 1.5, msg);
            if (pd6_full()) check(1, "OCR0A = 255 and COM0A1:0 = 2: constant high (datasheet)");
            if (pd6_period) {
                snprintf(msg, sizeof msg, "PWM frequency %.1f Hz ~ 976.6 Hz", 16e6 / (double)pd6_period);
                check(fabs(16e6 / (double)pd6_period - 976.5625) < 1.0, msg);
            }
        }
    }
    else if (!strcmp(demo, "B05")) {
        run_ms(200); lcd_text(l1, l2); printf("  t=0.2s LCD[%s|%s]\n", l1, l2);
        check(strncmp(l1, "Uptime 00:00:00", 15) == 0, "LCD initialised, uptime 00:00:00");
        run_ms(2900); lcd_text(l1, l2); printf("  t=3.1s LCD[%s|%s]\n", l1, l2);
        check(strncmp(l1, "Uptime 00:00:03", 15) == 0, "uptime shows 00:00:03 after 3.1 s");
        run_ms(62000); lcd_text(l1, l2); printf("  t=65.1s LCD[%s|%s]\n", l1, l2);
        check(strncmp(l1, "Uptime 00:01:05", 15) == 0, "uptime shows 00:01:05 after 65.1 s");
        check(strstr(l2, "0000006500") != NULL, "6500 ticks of 10 ms after 65 s");
    }
    else if (!strcmp(demo, "A03")) {
        set_adc_mv(1, 2500.0 * 1023.0 / 1024.0 + 1.0);   /* pot mid -> setpoint ~30.0 C */
        set_adc_mv(0, ntc_mv(25.0));
        run_ms(2600);
        printf("--- boot log ---\n%s\n----------------\n", uart_buf);
        check(strstr(uart_buf, "ThermoGuard-328") != NULL, "boot banner on UART");
        show("T=25 set=30 AUTO");
        lcd_text(l1, l2);
        check(strstr(l2, "NORM") && strstr(l2, "F:  0%"), "NORMAL state, fan off");
        check((portb() & 0x07) == 0x01, "green LED only");

        set_adc_mv(0, ntc_mv(32.0)); pwm_reset(); run_ms(1200); show("T=32 (WARN)");
        lcd_text(l1, l2);
        check(strstr(l2, "WARN") != NULL, "WARN state above setpoint");
        check(strstr(l2, "F: 44%") != NULL, "proportional duty 30+2.0*7 = 44%");

        set_adc_mv(0, ntc_mv(36.0)); pwm_reset(); run_ms(1200); show("T=36 (ALARM)");
        lcd_text(l1, l2);
        check(strstr(l2, "ALRM") && strstr(l2, "F:100%"), "ALARM state, fan forced to 100%");
        check(strstr(uart_buf, "# EVENT ALARM") != NULL, "alarm event logged on UART");
        int red_seen = 0, red_off_seen = 0;
        for (int i = 0; i < 20; i++) { run_ms(50); if (portb() & 0x04) red_seen = 1; else red_off_seen = 1; }
        check(red_seen && red_off_seen, "red LED blinking while unacknowledged");

        press('D', 3); run_ms(600); show("ACK pressed");
        lcd_text(l1, l2);
        check(strstr(l2, "ACK") != NULL, "ACK shown after INT1 button");
        check(strstr(uart_buf, "# EVENT ACK") != NULL, "ACK event logged");

        set_adc_mv(0, ntc_mv(28.0)); pwm_reset(); run_ms(1200); show("T=28 (cooled)");
        lcd_text(l1, l2);
        check(strstr(uart_buf, "ALARM CLEARED") != NULL, "alarm cleared after ACK + cool-down");
        check(strstr(l2, "NORM") && strstr(l2, "F:  0%"), "back to NORMAL, fan off (below hysteresis)");

        set_adc_mv(0, ntc_mv(30.5)); run_ms(1200); show("T=30.5 rising");
        lcd_text(l1, l2); check(strstr(l2, "F: 33%") != NULL, "fan on at setpoint +0.5 -> 33%");
        set_adc_mv(0, ntc_mv(29.5)); run_ms(1200); show("T=29.5 hysteresis");
        lcd_text(l1, l2); check(strstr(l2, "F: 30%") != NULL, "fan still on inside 1.0 C hysteresis (30%)");
        set_adc_mv(0, ntc_mv(28.8)); run_ms(1200); show("T=28.8 below band");
        lcd_text(l1, l2); check(strstr(l2, "F:  0%") != NULL, "fan off below setpoint - 1.0 C");

        press('D', 2); set_adc_mv(1, 3750); run_ms(1200); show("MODE -> MANUAL, pot 75%");
        lcd_text(l1, l2);
        check(strstr(l2, "MAN") && strstr(l2, "F: 75%"), "MANUAL mode: duty follows pot");
        check(strstr(l1, "S:30.0C") != NULL, "setpoint frozen in MANUAL");
        press('D', 2); set_adc_mv(1, 2500.0 * 1023.0 / 1024.0 + 1.0); run_ms(1200);

        set_adc_mv(0, 5000); run_ms(1200); show("sensor open");
        lcd_text(l1, l2);
        check(strstr(l1, "SENSOR OPEN") && strstr(l2, "F:100%") && pd6_full(), "open sensor -> FAULT, OCR0A = 255");
        set_adc_mv(0, 0); run_ms(1200); show("sensor short");
        lcd_text(l1, l2); check(strstr(l1, "SENSOR SHORT") && pd6_full(), "short sensor -> FAULT, OCR0A = 255");
        set_adc_mv(0, ntc_mv(25.0)); run_ms(1200);

        /* latched alarm without ACK: must stay ALRM after cooling, clear only after ACK */
        set_adc_mv(0, ntc_mv(36.0)); run_ms(1200);
        set_adc_mv(0, ntc_mv(28.0)); run_ms(1200); show("hot->cool, no ACK");
        lcd_text(l1, l2); check(strstr(l2, "ALRM") != NULL, "unacknowledged alarm stays latched after cooling");
        send_char('a'); run_ms(1200); show("'a' command");
        lcd_text(l1, l2); check(strstr(l2, "NORM") != NULL, "ACK via serial 'a' clears latched alarm once cool");
        size_t m2 = uart_len; send_char('s'); run_ms(300);
        check(strstr(&uart_buf[m2], "alarms=2") != NULL, "'s' prints stats (second alarm counted)");
        m2 = uart_len; send_char('?'); run_ms(300);
        check(strstr(&uart_buf[m2], "# cmds:") != NULL, "'?' prints help");
        send_char('m'); run_ms(1200); lcd_text(l1, l2);
        check(strstr(l2, "MAN") != NULL, "'m' toggles to MANUAL");
        send_char('m'); run_ms(1200);

        size_t mark = uart_len;
        send_char('h');
        run_ms(3500);
        printf("--- after hang test ---\n%s\n-----------------------\n", &uart_buf[mark]);
        check(strstr(&uart_buf[mark], "HANG TEST") != NULL, "hang test started");
        check(strstr(&uart_buf[mark], "reset cause: WATCHDOG") != NULL, "MCU restarted by the watchdog");
        check(strstr(&uart_buf[mark], "stored Tmax=36.0 C, alarms=2") != NULL, "Tmax and alarm count survived reset (EEPROM)");
        m2 = uart_len; send_char('c'); run_ms(300);
        check(strstr(&uart_buf[m2], "stats cleared") != NULL, "'c' clears stored stats");
        show("after WDT reset");
    }
    printf("RESULT %s: %d/%d checks passed\n", demo, checks - fails, checks);
    return fails ? 3 : 0;
}
