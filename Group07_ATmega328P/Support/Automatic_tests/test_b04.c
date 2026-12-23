/*
 * simavr test harness for B04_7Segment (ATmega328P @ 16 MHz).
 * Presses the buttons by driving PC0..PC2 low/high, samples the port
 * registers every 50 us, decodes which digit is lit and with which
 * segment pattern, and measures the multiplexing timing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim_avr.h"
#include "sim_elf.h"
#include "avr_ioport.h"
#include "sim_hex.h"

static avr_t *avr;
static int checks = 0, fails = 0;

static const uint8_t pat[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};

/* register addresses (data space) */
#define R_PINB 0x23
#define R_DDRB 0x24
#define R_PORTB 0x25
#define R_PINC 0x26
#define R_DDRC 0x27
#define R_PORTC 0x28
#define R_DDRD 0x2A
#define R_PORTD 0x2B

/* decoded display memory: last pattern seen on each digit */
static int shown[2] = {-1, -1};
static int overlap = 0;           /* both digits ON at the same sample */
static int ud01_driven = 0;       /* PD0/PD1 ever set as outputs       */
/* timing of PB1 (tens enable) */
static uint64_t t_rise = 0, t_fall = 0, on_time = 0, period = 0;
static int last_tens = 0;
static uint64_t on_min = ~0ULL, on_max = 0, per_min = ~0ULL, per_max = 0;
static int measure = 0;

static int decode(uint8_t p)
{
    for (int i = 0; i < 10; i++) if (pat[i] == p) return i;
    return -2;   /* unknown pattern */
}

static void sample(void)
{
    uint8_t pb = avr->data[R_PORTB], pd = avr->data[R_PORTD];
    uint8_t ddrd = avr->data[R_DDRD];
    int tens = (pb >> 1) & 1, ones = (pb >> 2) & 1;
    uint8_t p = (uint8_t)(((pd >> 2) & 0x3F) | ((pb & 1) << 6));
    if (ddrd & 0x03) ud01_driven = 1;
    if (tens && ones) overlap++;
    if (tens) shown[0] = decode(p);
    if (ones) shown[1] = decode(p);
    uint64_t c = avr->cycle;
    if (tens && !last_tens) {
        if (t_rise && measure) { period = c - t_rise;
            if (period < per_min) per_min = period; if (period > per_max) per_max = period; }
        t_rise = c;
    }
    if (!tens && last_tens) {
        t_fall = c; on_time = t_fall - t_rise;
        if (measure && t_rise) { if (on_time < on_min) on_min = on_time; if (on_time > on_max) on_max = on_time; }
    }
    last_tens = tens;
}

static void run_ms(double ms)
{
    uint64_t target = avr->cycle + (uint64_t)(ms * 16000.0);
    uint64_t next = avr->cycle;
    while (avr->cycle < target) {
        int st = avr_run(avr);
        if (st == cpu_Done || st == cpu_Crashed) { printf("!! CPU stopped (%d)\n", st); exit(2); }
        if (avr->cycle >= next) { sample(); next = avr->cycle + 800; }   /* 50 us */
    }
}

static void pin_c(int bit, int level)
{
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('C'), bit), level);
}

static void press(int bit, double hold_ms)
{
    pin_c(bit, 0); run_ms(hold_ms);
    pin_c(bit, 1); run_ms(80);
}

static void bouncy_press(int bit)
{
    /* contact bounce: 6 toggles 1 ms apart, then held low 150 ms */
    for (int i = 0; i < 6; i++) { pin_c(bit, i & 1); run_ms(1); }
    pin_c(bit, 0); run_ms(150);
    for (int i = 0; i < 6; i++) { pin_c(bit, !(i & 1)); run_ms(1); }
    pin_c(bit, 1); run_ms(80);
}

static int value(void) { return shown[0] * 10 + shown[1]; }

static void check(const char *id, const char *what, int expect)
{
    run_ms(30);                          /* let both digits refresh */
    int v = value();
    checks++;
    int ok = (shown[0] >= 0 && shown[1] >= 0 && v == expect);
    if (!ok) fails++;
    printf("%-8s %-46s expect %02d  shown %d%d  %s\n", id, what, expect,
           shown[0], shown[1], ok ? "PASS" : "FAIL");
}

int main(int argc, char **argv)
{
    elf_firmware_t f;
    memset(&f, 0, sizeof f);
    if (argc < 2) { fprintf(stderr, "usage: test_b04 B04_7Segment.hex\n"); return 1; }
    avr = avr_make_mcu_by_name("atmega328p");
    avr_init(avr);
    avr->frequency = 16000000;
    if (strstr(argv[1], ".hex")) {
        uint32_t size = 0, start = 0;
        uint8_t *code = read_ihex_file(argv[1], &size, &start);
        if (!code) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
        avr_loadcode(avr, code, size, start);
    } else {
        if (elf_read_firmware(argv[1], &f)) return 1;
        avr_load_firmware(avr, &f);
    }
    avr->log = 0;

    /* buttons released = external pull level high */
    for (int b = 0; b < 3; b++) pin_c(b, 1);

    run_ms(100);
    check("B04-C1", "power-up shows 00", 0);
    press(0, 150);
    check("B04-C2", "UP once -> 01", 1);
    for (int i = 0; i < 9; i++) press(0, 150);
    check("B04-C3", "UP 9 more -> 10 (carry into tens)", 10);
    for (int i = 0; i < 10; i++) press(1, 150);
    check("B04-C4", "DOWN 10 times -> 00", 0);
    press(1, 150);
    check("B04-C5", "DOWN at 00 wraps -> 99", 99);
    press(0, 150);
    check("B04-C6", "UP at 99 wraps -> 00", 0);
    press(0, 1000);
    check("B04-C7", "UP held 1 s counts once -> 01", 1);
    bouncy_press(0);
    check("B04-C8", "bouncy UP press counts once -> 02", 2);
    for (int i = 0; i < 5; i++) press(0, 150);
    press(2, 150);
    check("B04-C9", "RESET from 07 -> 00", 0);
    /* very short glitch (10 ms) must be ignored by the 30 ms debounce */
    pin_c(0, 0); run_ms(10); pin_c(0, 1); run_ms(80);
    check("B04-C10", "10 ms glitch on UP is ignored -> 00", 0);

    /* every value 01..99 and back to 00 must decode correctly */
    { int bad = 0;
      for (int v = 1; v <= 100; v++) { press(0, 120); run_ms(30); if (value() != v % 100) bad++; }
      checks++; if (bad) fails++;
      printf("%-8s %-46s bad=%d %s\n", "B04-C14", "UP x100 shows 01..99, 00 in order", bad, bad ? "FAIL" : "PASS"); }

    /* timing measurement over 200 ms */
    measure = 1; t_rise = 0; run_ms(200); measure = 0;
    printf("TIMING  tens-digit ON time %.3f..%.3f ms, period %.3f..%.3f ms (%.1f Hz)\n",
           on_min / 16000.0, on_max / 16000.0, per_min / 16000.0, per_max / 16000.0,
           16000000.0 / per_max);
    checks++;
    int tok = (on_min > 4.9 * 16000 && on_max < 5.6 * 16000 && per_min > 9.8 * 16000 && per_max < 11.0 * 16000);
    if (!tok) fails++;
    printf("%-8s %-46s %s\n", "B04-C11", "digit ON ~5 ms, frame ~10 ms", tok ? "PASS" : "FAIL");
    checks++; if (overlap) fails++;
    printf("%-8s %-46s samples=%d %s\n", "B04-C12", "never both digits ON together", overlap, overlap ? "FAIL" : "PASS");
    checks++; if (ud01_driven) fails++;
    printf("%-8s %-46s %s\n", "B04-C13", "PD0/PD1 (UART) never set as outputs", ud01_driven ? "FAIL" : "PASS");
    printf("RESULT  %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
