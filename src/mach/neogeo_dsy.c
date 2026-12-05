#include "neogeo_internal.h"
#include "../core/desync.h"

static void le(uint8_t **out, uint64_t value, unsigned bytes)
{
    while (bytes--) {
        *(*out)++ = (uint8_t)value;
        value >>= 8;
    }
}

void dp_ng_trace(DpNeoGeo *d, const NgEvent *e)
{
    uint8_t row[28], *p = row;
    le(&p, e->cycle, 8);
    le(&p, e->kind, 1);
    le(&p, e->device, 1);
    le(&p, e->domain, 1);
    le(&p, 0, 1);
    le(&p, e->address, 4);
    le(&p, e->offset, 4);
    le(&p, e->size, 4);
    le(&p, e->value, 4);
    uint64_t *n = &d->event_count[e->device][e->kind];
    uint64_t *h = &d->event_hash[e->device][e->kind];
    if (!(*n)++) *h = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < sizeof row; ++i) *h = (*h ^ row[i]) * UINT64_C(1099511628211);
    if (!d->raw_events || d->failed) return;
    if (d->trace_len > UINT32_MAX - sizeof row) { d->failed = 1; return; }
    if (d->trace_len + sizeof row > d->trace_cap) {
        size_t cap = d->trace_cap ? d->trace_cap * 2 : 65536;
        uint8_t *q = realloc(d->trace, cap);
        if (!q) { d->failed = 1; return; }
        d->trace = q;
        d->trace_cap = cap;
    }
    memcpy(d->trace + d->trace_len, row, sizeof row);
    d->trace_len += sizeof row;
}

unsigned dp_ng_domains(DpMachine *m, DpDomain *out, unsigned max)
{
    DpNeoGeo *d = dp_ng(m);
    const NgState *s = ng_state(d->ng);
    NgMainState c;
    ng_main_state(d->ng, &c);
    const z80_t *z = ng_sound_state(d->ng);
    unsigned n = 0;
    uint8_t *p;
#define DOMAIN(name, ptr, len) do { \
    if (n < max) out[n++] = (DpDomain){name, (const uint8_t *)(ptr), (uint32_t)(len)}; \
} while (0)
#define BEGIN(buf) (p = d->buf)
#define LE(value, bytes) le(&p, (value), (bytes))
#define END(name, buf) DOMAIN(name, d->buf, (size_t)(p - d->buf))
    DOMAIN("wram", s->wram, sizeof s->wram);
    DOMAIN("sram", s->sram, sizeof s->sram);
    DOMAIN("zram", s->zram, sizeof s->zram);
    BEGIN(vram);
    for (unsigned i = 0; i < 0x8800; ++i) LE(s->vram[i], 2);
    END("vram", vram);
    BEGIN(palette);
    for (unsigned bank = 0; bank < 2; ++bank)
        for (unsigned i = 0; i < 0x1000; ++i) LE(s->palette[bank][i], 2);
    END("palette", palette);
    BEGIN(cpu);
    for (unsigned i = 0; i < 8; ++i) LE(c.d[i], 4);
    for (unsigned i = 0; i < 8; ++i) LE(c.a[i], 4);
    LE(c.pc, 4); LE(c.usp, 4); LE(c.sr, 2); LE(c.opcode, 2);
    LE(c.stopped, 1); LE(c.fault, 1);
    END("m68k_regs", cpu);
    BEGIN(sound);
    LE(z->a, 1); LE(z->f, 1); LE(z->bc, 2); LE(z->de, 2); LE(z->hl, 2);
    LE(z->af2, 2); LE(z->bc2, 2); LE(z->de2, 2); LE(z->hl2, 2);
    LE(z->ix, 2); LE(z->iy, 2); LE(z->sp, 2); LE(z->pc, 2);
    LE(z->i, 1); LE((z->r & 127) | z->r7, 1); LE(z->im, 1);
    LE(z->iff1, 1); LE(z->iff2, 1); LE(z->halted, 1); LE(z->ei_delay, 1);
    LE(z->irq, 1); LE(z->nmi, 1); LE(z->irq_vector, 1); LE(z->fault, 1);
    END("z80_regs", sound);
    BEGIN(clock);
    LE(s->cycle, 8); LE(s->frame, 8); LE(s->zcycle, 8); LE(z->cycles, 8);
    LE(s->watchdog_at, 8); LE(c.cycles, 4); LE(c.instructions, 4);
    END("clocks", clock);
    BEGIN(video);
    LE(s->vaddr, 2); LE(s->vmod, 2); LE(s->vmode, 2); LE(s->vread, 2);
    LE(s->anim, 1); LE(s->anim_timer, 1); LE(s->timer_reload, 4); LE(s->raster_at, 8);
    LE(s->irq, 1); LE(s->sys & 0xa1, 1);
    END("lspc", video);
    BEGIN(board);
    LE(s->p_bank, 4);
    for (unsigned i = 0; i < 4; ++i) LE(s->m_bank[i], 1);
    LE(s->sys, 1); LE(s->sound_command, 1); LE(s->sound_reply, 1);
    LE(s->sound_pending, 1); LE(s->nmi_enable, 1);
    END("board", board);
    DOMAIN("board_ports", s->board_io, sizeof s->board_io);
    BEGIN(video_ctrl);
    LE(s->rtc_shift, 8); LE(s->rtc_pulse_origin, 8); LE(s->rtc_data_origin, 8);
    LE(s->rtc_pins, 1); LE(s->rtc_command, 1); LE(s->rtc_serial, 1);
    END("rtc_serial", video_ctrl);
    BEGIN(board);
    p = d->board + 32;
    LE(s->rtc_epoch, 4); LE(s->rtc_half_period, 4);
    DOMAIN("rtc", d->board + 32, 8);
    BEGIN(ym);
    LE(s->ym_at[0], 8); LE(s->ym_at[1], 8); LE(s->ym_status, 1);
    LE(s->ym_addr[0], 1); LE(s->ym_addr[1], 1);
    END("ym2610", ym);
    DOMAIN("ym2610_regs", s->ym_regs, sizeof s->ym_regs);
    BEGIN(inputs);
    LE(s->input.p1, 1); LE(s->input.p2, 1); LE(s->input.starts, 1);
    LE(s->input.coins, 1); LE(s->input.dips, 1); LE(s->input.test, 1);
    END("input", inputs);
    if (d->capture) {
        BEGIN(event_summary);
        for (unsigned device = 0; device < 4; ++device)
            for (unsigned kind = 0; kind <= NG_RESET; ++kind) {
                LE(d->event_count[device][kind], 8);
                LE(d->event_hash[device][kind], 8);
            }
        END("bus_digest", event_summary);
        if (d->raw_events) DOMAIN("ng_events", d->trace, d->trace_len);
        if (d->picture) DOMAIN("image", d->pixels, sizeof d->pixels);
    }
#undef END
#undef LE
#undef BEGIN
#undef DOMAIN
    return n;
}

int dp_ng_dump(DpMachine *m, DpDsyWriter *w, uint32_t frame)
{
    DpNeoGeo *d = dp_ng(m);
    if (d->picture) {
        ng_render(d->ng, d->pixels);
        uint8_t *p = (uint8_t *)d->pixels;
        for (unsigned i = 0; i < NG_WIDTH * NG_HEIGHT; ++i) le(&p, d->pixels[i], 4);
    }
    if (d->failed) {
        fprintf(stderr, "deepeel neogeo: cannot buffer Neo Geo bus events through frame %u\n", frame);
        return 0;
    }
    DpDomain domain[NG_CAPTURE_DOMAINS];
    const char *names[NG_CAPTURE_DOMAINS];
    const uint8_t *data[NG_CAPTURE_DOMAINS];
    uint32_t len[NG_CAPTURE_DOMAINS];
    unsigned n = dp_ng_domains(m, domain, NG_CAPTURE_DOMAINS);
    for (unsigned i = 0; i < n; ++i) {
        names[i] = domain[i].name;
        data[i] = domain[i].data;
        len[i] = domain[i].len;
    }
    if (!dp_dsy_frame(w, frame, n, names, data, len)) return 0;
    memset(d->event_count, 0, sizeof d->event_count);
    memset(d->event_hash, 0, sizeof d->event_hash);
    d->trace_len = 0;
    return 1;
}

void dp_neogeo_capture(DpMachine *m, int picture, int raw_events)
{
    DpNeoGeo *d = dp_ng(m);
    d->capture = 1;
    d->picture = picture;
    d->raw_events = raw_events;
}
