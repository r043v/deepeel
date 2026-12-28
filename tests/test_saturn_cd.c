// CD block (HLE): Play Disc counts frames from the start, Calculate/Get Actual Size and Get Sector Info use the
// commands 0x52/0x53/0x54, Get Buffer Size reports free/total blocks, transfer completion raises EHST.
#include <stdio.h>
#include <string.h>
#include "saturn.h"
#include "saturn_image.h"
#include "saturn_devices.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum { SECTORS = 64 };
static uint8_t disc[SECTORS * 2048];

static void command(Saturn *s, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
    const uint16_t v[4] = { cr1, cr2, cr3, cr4 };
    for (unsigned i = 0; i < 4; i++) {
        s->state.cd[0x18 + 4 * i] = (uint8_t)(v[i] >> 8);
        s->state.cd[0x19 + 4 * i] = (uint8_t)v[i];
    }
    saturn_cd_write(s, SATURN_CD_REGS + 0x24, 2, cr4);
    CHECK(!(s->state.cdb.hirq & 1));
    CHECK(s->state.cdb.cmd_cycles > 1);
    saturn_cd_advance(s, s->state.cdb.cmd_cycles - 1);
    CHECK(!(s->state.cdb.hirq & 1));
    saturn_cd_advance(s, 1);
    CHECK(s->state.cdb.hirq & 1);
}

static uint16_t cr(const Saturn *s, unsigned i) { return (uint16_t)(s->state.cd[0x18 + 4 * i] << 8 | s->state.cd[0x19 + 4 * i]); }

static void poke32(Saturn *s, uint32_t address, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) saturn_poke(s, address + i, value >> (24 - 8 * i));
}

// ST-162-062094: the lid (4.1, CDC_CdOpen: DCHG and EFLS before OPEN), status 06H with every report field invalid,
// TOC and file information lost until the lid is closed and the TOC read again (5.5), NODISC when there is none (4.1).
static void lid_and_disc_change(Saturn *s)
{
    static uint8_t second[SECTORS * 2048];
    memcpy(second, "SEGA SEGASATURN ", 16);
    saturn_reset(s, 0x06004000u, 0x06100000u);
    s->disc_toc = NULL;   // a plain data disc, one track
    s->disc = disc; s->disc_size = sizeof disc; s->disc_sector = 2048; s->disc_header = 0;
    saturn_cd_reset(s);
    command(s, 0x1080, 150, 0x0080, 8);                       // playing
    s->state.cdb.hirq = 0;
    saturn_cd_open_lid(s);
    CHECK(saturn_cd_lid_open(s));
    CHECK((s->state.cdb.hirq & 0x0220) == 0x0220);            // DCHG, EFLS
    command(s, 0x0000, 0, 0, 0);
    CHECK(cr(s, 0) == 0x06ff && cr(s, 1) == 0xffff && cr(s, 2) == 0xffff && cr(s, 3) == 0xffff);
    const unsigned buffered = s->state.cdb.buf_count;
    saturn_cd_advance(s, 100000000u);                         // nothing is read while it is open
    CHECK(s->state.cdb.buf_count == buffered);
    command(s, 0x0200, 0, 0, 0);
    CHECK(cr(s, 0) == 0x4600);
    saturn_cd_advance(s, s->state.cdb.delayed_hirq_cycles);
    unsigned bad = 0;
    for (unsigned i = 0; i < 408; i++) { uint32_t at; bad += saturn_cd_data_byte(s, &at) != 0xff; }
    CHECK(!bad);
    command(s, 0x0600, 0, 0, 0);
    command(s, 0x1080, 150, 0x0080, 1);                       // the console cannot close the lid: still open
    CHECK(cr(s, 0) >> 8 == 0x06 && saturn_cd_lid_open(s));
    command(s, 0x0400, 0, 0, 0);
    CHECK(saturn_cd_lid_open(s));
    command(s, 0x7300, 0, 0, 2);                              // file information: not there
    CHECK(cr(s, 0) >> 8 == 0xff && saturn_cd_lid_open(s));

    s->disc = second;
    saturn_cd_close_lid(s);
    CHECK(!saturn_cd_lid_open(s));
    command(s, 0x0000, 0, 0, 0);
    CHECK(cr(s, 0) >> 8 == 0x00);                             // BUSY while it spins up and reads the TOC
    saturn_cd_advance(s, s->state.cdb.startup_cycles);
    command(s, 0x0000, 0, 0, 0);
    CHECK(cr(s, 0) >> 8 == 0x01 && cr(s, 3) == 150);          // PAUSE at the start of the disc
    command(s, 0xe100, 0, 0, 0);
    CHECK(cr(s, 1) == 0);                                     // the new disc is not authenticated yet
    command(s, 0x0200, 0, 0, 0);
    CHECK(cr(s, 0) == 0x4100);
    saturn_cd_advance(s, s->state.cdb.delayed_hirq_cycles);
    uint8_t first[4];
    for (unsigned i = 0; i < 4; i++) { uint32_t at; first[i] = saturn_cd_data_byte(s, &at); }
    CHECK(first[0] == 0x41 && first[3] == 150);
    command(s, 0x0600, 0, 0, 0);

    saturn_cd_open_lid(s);
    s->disc = NULL; s->disc_size = 0;
    command(s, 0x0000, 0, 0, 0);
    CHECK(saturn_cd_lid_open(s));                             // an empty open drive is OPEN, not NODISC
    saturn_cd_close_lid(s);
    command(s, 0x0000, 0, 0, 0);
    CHECK(cr(s, 0) == 0x07ff && cr(s, 1) == 0xffff);
}

int main(int argc, char **argv)
{
    static Saturn s;
    saturn_reset(&s, 0x06004000u, 0x06100000u);
    s.disc = disc; s.disc_size = sizeof disc; s.disc_sector = 2048; s.disc_header = 0;
    saturn_cd_reset(&s);

    static const uint8_t bios[8] = {0};
    s.bios = bios;
    s.bios_size = sizeof bios;
    saturn_cd_reset(&s);
    command(&s, 0x0100, 0, 0, 0);
    CHECK(cr(&s, 0) == 0);
    command(&s, 0x0200, 0, 0, 0);
    CHECK(cr(&s, 0) & 0x8000);
    saturn_cd_advance(&s, s.state.cdb.startup_cycles);
    CHECK(s.state.cdb.startup_cycles == 0);
    command(&s, 0x0200, 0, 0, 0);
    CHECK(cr(&s, 0) == 0x4100);
    s.bios = NULL;
    s.bios_size = 0;
    saturn_cd_reset(&s);

    command(&s, 0x0100, 0, 0, 0);
    CHECK(cr(&s, 0) == 0x0100 && cr(&s, 1) == 2 && cr(&s, 2) == 0 && cr(&s, 3) == 0x0600);
    command(&s, 0x0200, 0, 0, 0);
    CHECK(cr(&s, 0) == 0x4100 && cr(&s, 1) == 204);
    command(&s, 0x0200, 0, 0, 0);
    CHECK(cr(&s, 0) & 0x8000);
    command(&s, 0x0600, 0, 0, 0);

    command(&s, 0x5000, 0, 0, 0);                              // Get Buffer Size
    CHECK(cr(&s, 1) == SATURN_CD_BUFFER && cr(&s, 3) == SATURN_CD_BUFFER);
    CHECK((cr(&s, 2) >> 8) == 24);

    command(&s, 0x1080, 0x0000 + 160, 0x0080, 3);             // Play Disc: frame address 160, 3 frames
    CHECK(cr(&s, 0) == 0x0080 && cr(&s, 1) == 0x4101 && cr(&s, 3) == 150);
    const unsigned seek = s.state.cdb.seek_cycles;
    CHECK(seek > 1);
    saturn_cd_advance(&s, seek - 1);
    CHECK(s.state.cdb.buf_count == 0);
    saturn_cd_advance(&s, 1);
    CHECK(s.state.cdb.buf_count == 1);
    CHECK(s.state.cdb.pace_acc == 0);
    const unsigned sector_cycles = s.state.smpc_dot352 ? 190910u : 179161u;   // ceil(master clock / 150)
    saturn_cd_advance(&s, sector_cycles - 1u);
    CHECK(s.state.cdb.buf_count == 1);
    saturn_cd_advance(&s, 1);
    CHECK(s.state.cdb.buf_count == 2);
    while (s.state.cdb.buf_count < 3 && s.state.cdb.pend_count)
        saturn_cd_advance(&s, saturn_cd_deadline(&s));
    command(&s, 0x5100, 0, 0, 0);                              // Get Sector Number
    CHECK(cr(&s, 3) == 3);
    command(&s, 0x5200, 1, 0x0000, 2);                         // Calculate Actual Size: 2 sectors from the second
    command(&s, 0x5300, 0, 0, 0);                              // Get Actual Size
    CHECK(cr(&s, 1) == 2 * 1024);                              // 2048-byte sectors counted in words
    command(&s, 0x5400, 2, 0, 0);                              // Get Sector Info of the third sector
    CHECK((cr(&s, 0) & 0xff) == 0 && cr(&s, 1) == 162);
    s.state.cdb.hirq &= (uint16_t)~0x0080u;
    command(&s, 0x6100, 0, 0, 1);                              // Get Sector Data
    CHECK(cr(&s, 0) & 0x4000);                                // DTREQ
    CHECK(s.state.cdb.hirq & 0x0002);                          // DRDY
    CHECK(!(s.state.cdb.hirq & 0x0080));                       // EHST waits for End Data Transfer
    const uint32_t dst = 0x06008000u;
    for (unsigned i = 0; i < 20; i++) disc[10 * 2048 + i] = 0x40 + i;
    saturn_poke(&s, dst + 17, 0x99);
    poke32(&s, SATURN_SCU, 0x25818000u);
    poke32(&s, SATURN_SCU + 4, dst);
    poke32(&s, SATURN_SCU + 8, 17);
    poke32(&s, SATURN_SCU + 0x0c, 2);
    poke32(&s, SATURN_SCU + 0x14, 7);
    poke32(&s, SATURN_SCU + 0x10, 0x101);
    saturn_mmio_write(&s, SATURN_SCU + 0x10, 4, 0, 0x101);
    CHECK(s.state.dma_unsupported == 0);
    CHECK(s.state.cdb.xfer_pos == 17);
    for (unsigned i = 0; i < 17; i++) CHECK(saturn_peek(&s, dst + i) == 0x40 + i);
    CHECK(saturn_peek(&s, dst + 17) == 0x99);
    command(&s, 0x0600, 0, 0, 0);
    CHECK(!(s.state.cdb.hirq & 0x0080) && s.state.cdb.delayed_hirq_cycles);
    saturn_cd_advance(&s, s.state.cdb.delayed_hirq_cycles);
    CHECK(s.state.cdb.hirq & 0x0080);
    s.state.cdb.hirq = 0;
    command(&s, 0x6200, 0, 0, 0xffff);                         // Delete Sector Data
    CHECK(!(s.state.cdb.hirq & 0x0080) && s.state.cdb.delayed_hirq_cycles);
    saturn_cd_advance(&s, s.state.cdb.delayed_hirq_cycles);
    CHECK(s.state.cdb.hirq & 0x0080);
    command(&s, 0x5100, 0, 0, 0);
    CHECK(cr(&s, 3) == 0);
    disc[16 * 2048 + 156 + 2] = 17;                           // Root directory at LBA 17
    disc[16 * 2048 + 156 + 11] = 8;                          // 2048 bytes
    command(&s, 0x7000, 0, 0x00ff, 0xffff);                   // Change to root
    CHECK(!(s.state.cdb.hirq & 0x0200));                      // EFLS waits for the private read
    const unsigned directory_read = (unsigned)s.state.cdb.dir_cycles;
    CHECK(directory_read > 1);
    saturn_cd_advance(&s, directory_read - 1);
    CHECK(!(s.state.cdb.hirq & 0x0200));
    saturn_cd_advance(&s, 1);
    CHECK(s.state.cdb.hirq & 0x0200);
    CHECK(s.state.cdb.fad == 168 && s.state.cdb.buf_count == 0);

    uint8_t *dir = disc + 17 * 2048;
    dir[0] = dir[34] = 34;                                  // Directory and parent records
    dir[68] = 48; dir[68 + 32] = 1;                          // File ID 2, one-byte name
    dir[68 + 34 + 4] = 0x88;
    dir[68 + 34 + 6] = 'X'; dir[68 + 34 + 7] = 'A';
    dir[68 + 34 + 8] = 27;                                  // XA file number differs from record ID
    command(&s, 0x7300, 0, 0, 2);
    CHECK(cr(&s, 0) & 0x4000);
    CHECK(s.state.cdb.inline_buf[10] == 27 && s.state.cdb.inline_buf[11] == 0x88);
    dir[68 + 34 + 6] = 0;
    command(&s, 0x0600, 0, 0, 0);
    command(&s, 0x7300, 0, 0, 2);
    CHECK(s.state.cdb.inline_buf[10] == 0 && s.state.cdb.inline_buf[11] == 0);

    command(&s, 0x5100, 0, 0, 0);
    saturn_cd_advance(&s, s.state.cdb.report_cycles);
    CHECK(!(cr(&s, 0) & 0x2000));                             // Unread command result stays visible
    saturn_cd_read(&s, SATURN_CD_REGS + 0x24, 2);
    saturn_cd_advance(&s, s.state.cdb.report_cycles);
    CHECK(cr(&s, 0) & 0x2000);                                // Periodic report after CR4 acknowledgement

    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0080, 3);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles);
    saturn_cd_write(&s, SATURN_CD_REGS + 8, 2, ~0x0010u);
    command(&s, 0x11ff, 0xffff, 0, 0);                       // Pause the in-flight play
    saturn_cd_advance(&s, 2 * 180523u);
    CHECK(!(s.state.cdb.hirq & 0x0010));                      // Pause did not complete the interrupted play
    command(&s, 0x5100, 0, 0, 0);
    CHECK(cr(&s, 3) == 1);                                   // Keep the buffered sector
    command(&s, 0x4800, 0, 0, 0);
    saturn_cd_advance(&s, 2 * 180523u);
    command(&s, 0x5100, 0, 0, 0);
    CHECK(cr(&s, 3) == 0);                                   // The old play cannot refill the selector
    command(&s, 0x1080, 170, 0x0080, 2);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles);
    command(&s, 0x5400, 0, 0, 0);
    CHECK(cr(&s, 1) == 170);

    // Change the end during a seek and again after the first sector.
    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0080, 8);
    command(&s, 0x1080, 160, 0xff80, 6);
    CHECK(s.state.cdb.seek_cycles == saturn_frame_cycles(&s));   // minimum servo settle time
    saturn_cd_advance(&s, s.state.cdb.seek_cycles);
    saturn_cd_advance(&s, 90000);
    command(&s, 0x1080, 160, 0xff80, 3);
    CHECK(!s.state.cdb.seek_cycles && s.state.cdb.pace_acc >= 90000);
    CHECK(s.state.cdb.pend_fad == 161 && s.state.cdb.pend_count == 2);
    saturn_cd_advance(&s, 3 * 180523u);
    CHECK(s.state.cdb.buf_count == 3 && s.state.cdb.fad == 163);

    static const SaturnToc toc = { .track = { 0x41000096, 0x010000d6, 0x010000e2 },
                                   .count = 3, .lead_out = 0x104 };
    s.disc_toc = &toc;
    saturn_cd_reset(&s);
    command(&s, 0x0300, 0, 0, 0);
    CHECK(cr(&s, 3) == 0x104);
    command(&s, 0x0200, 0, 0, 0);
    CHECK(s.state.cdb.inline_buf[4] == 1 && s.state.cdb.inline_buf[7] == 0xd6);
    CHECK(s.state.cdb.inline_buf[400] == 1 && s.state.cdb.inline_buf[401] == 3);

    command(&s, 0x1080, 226, 0x0080, 1);
    CHECK(cr(&s, 1) == 0x4101);
    command(&s, 0, 0, 0, 0);
    // StartSeek reports BUSY while the pickup starts, then SEEK during the travel.
    CHECK(cr(&s, 0) == 0x0000 && cr(&s, 1) == 0x0103 && cr(&s, 3) == 226);
    saturn_cd_advance(&s, s.state.cdb.pace_acc + 1);
    command(&s, 0, 0, 0, 0);
    CHECK(cr(&s, 0) == 0x0400 && cr(&s, 1) == 0x0103);

    // Long seek, hardware model: the Sega Overview Manual gives a 500 ms average access for a 1/3-stroke
    // seek (90000 sectors), so 15000 sectors take about five frames.
    command(&s, 0x1080, 226 + 15000, 0x0080, 1);
    CHECK(s.state.cdb.seek_cycles > 4u * saturn_frame_cycles(&s) && s.state.cdb.seek_cycles < 6u * saturn_frame_cycles(&s));
    // Saturnus wraps the travel product at 32 bits before dividing.
    const uint32_t stroke = 15000u * (44100u * 256u);
    const uint64_t seek_clocks = 256000u + 4u * 75264u + stroke / 300000u / 2u;
    saturn_cd_set_reference_seek(&s, 1);
    command(&s, 0x1080, 226, 0x0080, 1);
    command(&s, 0x1080, 226 + 15000, 0x0080, 1);
    CHECK(s.state.cdb.seek_cycles == seek_clocks * sector_cycles / 75264u);
    unsigned detect_delay = 0;
    // Two pickup ticks from detection to PEND in replay. Advancing up
    // to the first report in small steps must preserve the deadline.
    for (unsigned split = 0; split < 3; split++) {
        saturn_cd_reset(&s);
        command(&s, 0x1080, 160, 0x0080, 1);
        const unsigned extra = split == 2 ? 40 : 0;
        saturn_cd_advance(&s, s.state.cdb.seek_cycles + extra);
        CHECK(s.state.cdb.buf_count == 1);
        CHECK(s.state.cdb.pace_acc == extra);
        unsigned detect = s.state.cdb.end_detect_cycles;
        CHECK(detect > 1);
        detect_delay = detect + extra;
        if (split) {
            saturn_cd_advance(&s, detect - 1);
            detect = 1;
        }
        saturn_cd_advance(&s, detect);
        CHECK(s.state.cdb.status == 0);
        CHECK(s.state.cdb.end_pause_cycles == 2 * sector_cycles);
        saturn_cd_advance(&s, 2 * sector_cycles - 1);
        CHECK(!(s.state.cdb.hirq & 0x10));
        saturn_cd_advance(&s, 1);
        CHECK(s.state.cdb.hirq & 0x10);
        CHECK(s.state.cdb.status == 1);
    }
    // Pause after the last data sector cancels PEND without resetting
    // rotation, including the interval before the first short report.
    for (unsigned reports = 0; reports < 3; reports++) {
        saturn_cd_reset(&s);
        command(&s, 0x1080, 160, 0x0080, 1);
        saturn_cd_advance(&s, s.state.cdb.seek_cycles);
        if (reports) saturn_cd_advance(&s, detect_delay + (reports - 1) * sector_cycles);
        command(&s, 0x11ff, 0xffff, 0, 0);
        CHECK(cr(&s, 0) == 0x0080);
        const unsigned remaining = detect_delay + (reports ? sector_cycles : 0) - s.state.cdb.pace_acc;
        CHECK(s.state.cdb.end_pause_cycles == remaining && remaining > 1);
        saturn_cd_advance(&s, remaining - 1);
        CHECK(s.state.cdb.status == 0);
        saturn_cd_advance(&s, 1);
        CHECK(s.state.cdb.status == 1 && s.state.cdb.buf_count == 1);
        saturn_cd_advance(&s, 2 * sector_cycles);
        CHECK(!(s.state.cdb.hirq & 0x10));
    }
    // Pause during a CD-DA seek waits for the first short report.
    for (unsigned extra = 0; extra <= 40; extra += 40) {
        saturn_cd_reset(&s);
        command(&s, 0x1080, 226, 0x0080, 2);
        command(&s, 0x11ff, 0xffff, 0, 0);
        CHECK(cr(&s, 0) == 0 && s.state.cdb.seek_cycles > s.state.cdb.pace_acc);
        saturn_cd_advance(&s, s.state.cdb.pace_acc);
        CHECK(s.state.cdb.status == 4);
        saturn_cd_advance(&s, s.state.cdb.seek_cycles + extra);
        CHECK(s.state.cdb.end_pause_cycles + extra == detect_delay);
        CHECK(s.state.cdb.report_cycles == s.state.cdb.end_pause_cycles);
        saturn_cd_advance(&s, s.state.cdb.end_pause_cycles - 1);
        CHECK(s.state.cdb.status != 1);
        saturn_cd_advance(&s, 1);
        CHECK(s.state.cdb.status == 1 && s.state.cdb.fad == 226);
        CHECK(!s.state.cdb.buf_count && !s.state.cdb.pend_count && !(s.state.cdb.hirq & 0x10));
    }
    // A data seek includes one sector between prefetch and delivery.
    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0080, 2);
    const unsigned data_seek = s.state.cdb.seek_cycles;
    command(&s, 0x11ff, 0xffff, 0, 0);
    CHECK(s.state.cdb.seek_cycles < data_seek - sector_cycles);
    CHECK(s.state.cdb.seek_cycles > data_seek - 2 * sector_cycles);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles + detect_delay);
    CHECK(s.state.cdb.status == 1 && !s.state.cdb.buf_count && !(s.state.cdb.hirq & 0x10));

    // Pause just after prefetch must use the report already in flight.
    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0080, 2);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles - sector_cycles);
    command(&s, 0x11ff, 0xffff, 0, 0);
    CHECK(!s.state.cdb.seek_cycles && s.state.cdb.pace_acc > 0);
    CHECK(s.state.cdb.end_pause_cycles + s.state.cdb.pace_acc == detect_delay);
    saturn_cd_advance(&s, s.state.cdb.end_pause_cycles);
    CHECK(s.state.cdb.status == 1 && !s.state.cdb.buf_count && !(s.state.cdb.hirq & 0x10));

    // The last streamed sector follows the same report schedule as a single sector.
    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0080, 2);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles);
    CHECK(s.state.cdb.buf_count == 1);
    saturn_cd_advance(&s, sector_cycles);
    CHECK(s.state.cdb.buf_count == 2);
    CHECK(s.state.cdb.end_pause_cycles == detect_delay + 2 * sector_cycles);
    saturn_cd_advance(&s, detect_delay + 2 * sector_cycles - 1);
    CHECK(!(s.state.cdb.hirq & 0x10) && s.state.cdb.status == 0);
    saturn_cd_advance(&s, 1);
    CHECK((s.state.cdb.hirq & 0x10) && s.state.cdb.status == 1);
    s.state.cdb.hirq &= ~0x10u;
    command(&s, 0x11ff, 0xffff, 0, 0);
    CHECK(cr(&s, 0) == 0x0080);   // BUSY on a data track
    CHECK(s.state.cdb.end_pause_cycles == sector_cycles + detect_delay - s.state.cdb.pace_acc);
    saturn_cd_advance(&s, s.state.cdb.end_pause_cycles);
    CHECK(s.state.cdb.status == 1 && s.state.cdb.buf_count == 2 && !(s.state.cdb.hirq & 0x10));
    saturn_cd_set_reference_seek(&s, 0);

    // ST-162 4.2 / 6.5: play mode bits 6-0 give the repeat count (15: for ever, 0x7f: unchanged), the range is played
    // again from its start, the report counts the repeats and PEND comes after the last one.
    for (unsigned repeats = 0; repeats <= 2; repeats += 2) {
        saturn_cd_reset(&s);
        command(&s, 0x1080, 160, (uint16_t)(repeats << 8 | 0x80), 3);
        s.state.cdb.hirq &= (uint16_t)~0x10u;
        for (unsigned i = 0; i < 1000 && !(s.state.cdb.hirq & 0x10); i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
        CHECK(s.state.cdb.hirq & 0x10);
        CHECK(s.state.cdb.status == 1 && s.state.cdb.buf_count == 3 * (repeats + 1));
        command(&s, 0, 0, 0, 0);
        CHECK((cr(&s, 0) & 0x0f) == repeats);
        command(&s, 0x5400, (uint16_t)(3 * repeats), 0, 0);      // the last pass starts at the start position again
        CHECK(cr(&s, 1) == 160);
    }
    saturn_cd_reset(&s);
    command(&s, 0x1080, 160, 0x0f80, 3);                       // infinite
    s.state.cdb.hirq &= (uint16_t)~0x10u;
    for (unsigned i = 0; i < 1000 && s.state.cdb.buf_count < 60; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    CHECK(s.state.cdb.buf_count >= 60 && !(s.state.cdb.hirq & 0x10));
    command(&s, 0, 0, 0, 0);
    CHECK((cr(&s, 0) & 0x0f) == 0x0e);                          // the report stops at 14
    // ST-162 4.2: on a full CD buffer the drive pauses and raises BFUL; play goes on by itself once there is room.
    for (unsigned i = 0; i < 4000 && s.state.cdb.buf_count < SATURN_CD_BUFFER; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    CHECK(s.state.cdb.buf_count == SATURN_CD_BUFFER && (s.state.cdb.hirq & 0x08));
    command(&s, 0, 0, 0, 0);
    CHECK((cr(&s, 0) >> 8) == 1);
    command(&s, 0x6200, 0, 0, 100);                             // Delete Sector Data
    for (unsigned i = 0; i < 4000 && s.state.cdb.buf_count < SATURN_CD_BUFFER - 90; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    for (unsigned i = 0; i < 4; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    CHECK(s.state.cdb.buf_count > SATURN_CD_BUFFER - 100 && s.state.cdb.status == 3);
    for (unsigned i = 0; i < 4000 && s.state.cdb.buf_count < SATURN_CD_BUFFER; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    command(&s, 0x11ff, 0xffff, 0, 0);                          // Pause on a full buffer stops the play for good
    command(&s, 0x6200, 0, 0, 100);
    for (unsigned i = 0; i < 20; i++) saturn_cd_advance(&s, saturn_cd_deadline(&s));
    CHECK(s.state.cdb.buf_count == SATURN_CD_BUFFER - 100);

    memcpy(disc, "SEGA SEGASATURN ", 16);
    saturn_cd_reset(&s);
    command(&s, 0xe100, 0, 0, 0);
    CHECK(cr(&s, 1) == 0);
    saturn_cd_write(&s, SATURN_CD_REGS + 8, 2, ~0x0200u);
    command(&s, 0xe000, 0, 0, 0);
    CHECK(!(s.state.cdb.hirq & 0x0200) && s.state.cdb.auth_cycles);
    command(&s, 0xe100, 0, 0, 0);
    CHECK(cr(&s, 0) == 0xffff && cr(&s, 1) == 0xffff);
    saturn_cd_advance(&s, s.state.cdb.auth_cycles);
    CHECK(s.state.cdb.hirq & 0x0200);
    command(&s, 0xe100, 0, 0, 0);
    CHECK(cr(&s, 0) == 0 && cr(&s, 1) == 4);
    saturn_cd_advance(&s, s.state.cdb.auth_seek_cycles);
    command(&s, 0xe100, 0, 0, 0);
    CHECK(cr(&s, 0) == 0x0100 && cr(&s, 1) == 4);

    // Two XA files share a physical stream. Route misses from selector 0
    // to selector 1, with an independent FAD range on each selector.
    static uint8_t xa[5][2352];
    SaturnToc xa_toc = {0};
    xa_toc.count = 2;
    xa_toc.track[1] = 0x410000a0u;
    xa_toc.lead_out = 165;
    xa_toc.mode2_bin = xa[0];
    xa_toc.mode2_size = sizeof xa;
    for (unsigned i = 0; i < 5; i++) {
        xa[i][15] = 2;
        xa[i][16] = 1 + (i & 1);
        xa[i][18] = 8;
        memcpy(xa[i] + 20, xa[i] + 16, 4);
        memset(xa[i] + 24, 0x50 + i, 2048);
    }
    s.disc_toc = &xa_toc;
    command(&s, 0x0400, 0, 0, 0);
    for (unsigned i = 0; i < 2; i++) {
        command(&s, 0x4441, 0, i << 8, 0);
        command(&s, 0x42ff, 0xffff, (i << 8) | (i + 1), 0xffff);
        command(&s, 0x4000, 160 + i, i << 8, 4 - i);
        command(&s, 0x4603, i ? 0x01ff : 0x0001, i << 8, 0);
    }
    command(&s, 0x3000, 0, 0, 0);
    command(&s, 0x1080, 160, 0x0080, 5);
    saturn_cd_advance(&s, s.state.cdb.seek_cycles);
    for (unsigned i = 0; i < 4; i++) saturn_cd_advance(&s, 190909);
    CHECK(s.state.cdb.buf_count == 4 && !s.state.cdb.pend_count);
    for (unsigned i = 0; i < 2; i++) {
        command(&s, 0x5100, 0, i << 8, 0);
        CHECK(cr(&s, 3) == 2);
        command(&s, 0x5400, 1, i << 8, 0);
        CHECK(cr(&s, 1) == 162 + i && cr(&s, 2) == (i + 1) * 256 && cr(&s, 3) == 0x0800);
    }
    command(&s, 0x6300, 0, 0, 0xffff);
    for (unsigned j = 0; j < 4096; j++) {
        uint32_t offset;
        CHECK(saturn_cd_data_byte(&s, &offset) == 0x50 + 2 * (j / 2048));
    }
    command(&s, 0x0600, 0, 0, 0);
    CHECK(s.state.cdb.buf_count == 2);
    command(&s, 0x6200, 0, 0x0100, 1);
    command(&s, 0x5400, 0, 0x0100, 0);
    CHECK(cr(&s, 1) == 163);
    command(&s, 0x4800, 0, 0x0100, 0);
    CHECK(!s.state.cdb.buf_count);

    // ST-162 5.4 and CDC_SetSctLen: at 2048 a mode 2 form 2 sector gives its 2324 bytes; 2336 starts at the
    // subheader, 2340 at the header, 2352 is the whole sector.  Calculate Actual Size follows.
    for (unsigned i = 0; i < 2; i++) { xa[i][12] = 0x00; xa[i][13] = 0x02; xa[i][14] = (uint8_t)(0x10 + i); }
    xa[1][18] = xa[1][22] = 0x20;                               // form 2
    for (unsigned i = 0; i < 2324; i++) xa[1][24 + i] = (uint8_t)(i * 7u);
    for (unsigned code = 0; code < 4; code++) {
        static const unsigned length[4] = { 2048, 2336, 2340, 2352 }, start[4] = { 24, 16, 12, 0 };
        const unsigned first = length[code], second = code ? length[code] : 2324;
        saturn_cd_reset(&s);
        command(&s, (uint16_t)(0x6000 | code), 0, 0, 0);
        command(&s, 0x1080, 160, 0x0080, 2);
        saturn_cd_advance(&s, s.state.cdb.seek_cycles);
        saturn_cd_advance(&s, 190909);
        CHECK(s.state.cdb.buf_count == 2);
        command(&s, 0x5200, 0, 0, 2);
        command(&s, 0x5300, 0, 0, 0);
        CHECK(cr(&s, 1) == (first + second) / 2);
        command(&s, 0x6100, 0, 0, 2);
        unsigned bad = 0;
        for (unsigned j = 0; j < first + second; j++) {
            uint32_t offset;
            const uint8_t got = saturn_cd_data_byte(&s, &offset);
            const uint8_t want = j < first ? xa[0][start[code] + j] : xa[1][start[code] + j - first];
            bad += got != want;
        }
        CHECK(!bad);
        command(&s, 0x0600, 0, 0, 0);
        CHECK(cr(&s, 1) == (first + second) / 2);
    }

    lid_and_disc_change(&s);

    for (int i = 1; i < argc; i++) {
        SaturnImage image;
        char error[512];
        if (!saturn_image_open(&image, argv[i], 0, 0, error, sizeof error)) {
            fprintf(stderr, "%s\n", error);
            return 1;
        }
        memset(&s, 0, sizeof s);
        CHECK(saturn_boot(&s, &image));
        const uint32_t fad = image.toc.track[1] & 0xffffffu;
        CHECK(fad == 175 && image.toc.lead_out == 176);
        command(&s, 0x1080, fad, 0x0080, 1);
        CHECK(cr(&s, 0) == 0x0080 && cr(&s, 1) == 0x4101);
        command(&s, 0, 0, 0, 0);
        CHECK(cr(&s, 0) == 0x0000 && cr(&s, 1) == 0x4102 && cr(&s, 3) == fad);
        saturn_cd_advance(&s, s.state.cdb.pace_acc + 1);
        command(&s, 0, 0, 0, 0);
        CHECK(cr(&s, 0) == 0x0400 && cr(&s, 1) == 0x4102);
        saturn_cd_advance(&s, s.state.cdb.seek_cycles);
        CHECK(s.state.cdb.buf_count == 1);
        command(&s, 0x6100, 0, 0, 1);
        for (unsigned j = 0; j < 2048; j++) {
            uint32_t offset;
            const uint8_t value = saturn_cd_data_byte(&s, &offset);
            if (value != (uint8_t)j || offset != (fad - 150) * 2048 + j) {
                fprintf(stderr, "bad XA payload at byte %u in %s\n", j, argv[i]);
                fails++;
                break;
            }
        }
        saturn_cd_open_lid(&s);                                  // the same file as the next disc of a set
        CHECK(saturn_change_disc(&s, &image, argv[i], error, sizeof error));
        CHECK(s.disc == image.disc && s.disc_size == image.disc_size && s.disc_toc == &image.toc);
        CHECK(!saturn_change_disc(&s, &image, "no such disc.cue", error, sizeof error) && s.disc == image.disc);
        saturn_cd_close_lid(&s);
        saturn_image_close(&image);
    }

    printf(fails ? "saturn_cd: FAIL\n" : "saturn_cd: ok\n");
    return fails != 0;
}
