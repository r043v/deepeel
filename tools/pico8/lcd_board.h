/* Test firmware only. The SAMD21 SysTick counts down once per CPU cycle. */
struct LcdBatch {
    uint32_t rows, cycles, peak_cycles, peak_cycles_frame;
    uint32_t us, peak_us, peak_us_frame, frames;
};
struct LcdProbe {
    uint32_t ticks_ms, cpu, spi, done;
    LcdBatch batch[3];
};
volatile LcdProbe p8_lcd_probe;
static volatile uint32_t probe_start, probe_cycles, probe_rows, probe_active;

static inline uint32_t probe_timer() {
    return *(volatile uint32_t *)0xe000e018u;
}

static void probe_begin() {
    if (p8_lcd_probe.done >= 360) return;
    p8_lcd_probe.ticks_ms = *(volatile uint32_t *)0xe000e014u + 1;
    p8_lcd_probe.cpu = m0_clock_mhz();
    p8_lcd_probe.spi = m0_clock_lcd_spi();
    probe_cycles = probe_rows = 0;
    probe_active = 1;
    probe_start = m0_micros();
}

static void probe_end() {
    if (!probe_active) return;
    uint32_t us = m0_micros() - probe_start;
    probe_active = 0;
    uint32_t n = p8_lcd_probe.done;
    volatile LcdBatch &b = p8_lcd_probe.batch[n / 120];
    b.rows += probe_rows;
    b.cycles += probe_cycles;
    b.us += us;
    if (probe_cycles > b.peak_cycles) {
        b.peak_cycles = probe_cycles;
        b.peak_cycles_frame = n + 1;
    }
    if (us > b.peak_us) {
        b.peak_us = us;
        b.peak_us_frame = n + 1;
    }
    b.frames++;
    p8_lcd_probe.done = n + 1;
}
