// test_pce.c: the PC Engine bridge (m0boy's HuC6280 machine) and explorer
// contract.  The HuCard is built in-code (no fixture file): a reset flow
// mapping hardware, WRAM and a data page through TAM, a conditional on WRAM
// (one side natural, the other forced), data reads from the mapped page, a
// copy into the VDC data port and an idle loop that must be cut and counted.
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "../src/platform/pce/pce.h"
#include "../src/platform/pce/explore.h"
#include "../src/platform/pce/tas.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { ROM_SIZE = 0x4000 };

static void build(uint8_t *rom) {
    memset(rom, 0, ROM_SIZE);
    static const uint8_t code[] = {
        0x78,                   // 00 SEI
        0xD4,                   // 01 CSH
        0xA9, 0xFF, 0x53, 0x01, // 02 MPR0 = $FF (hardware)
        0xA9, 0xF8, 0x53, 0x02, // 06 MPR1 = $F8 (WRAM)
        0xA9, 0x01, 0x53, 0x04, // 0A MPR2 = page 1
        0xAD, 0x00, 0x20,       // 0E LDA $2000 (WRAM, zero)
        0xD0, 0x05,             // 11 BNE $18 (the forced side)
        0xAD, 0x00, 0x40,       // 13 LDA $4000 (cell $2000)
        0x80, 0x03,             // 16 BRA $1B
        0xAD, 0x08, 0x40,       // 18 LDA $4008 (cell $2008)
        0x03, 0x02,             // 1B ST0 #2 (VRAM write register)
        0xAD, 0x10, 0x40,       // 1D LDA $4010 (cell $2010)
        0x8D, 0x02, 0x00,       // 20 STA $0002 (VDC data)
        0x80, 0xFE,             // 23 BRA $23 (idle)
    };
    memcpy(rom, code, sizeof code);
    for (unsigned i = 0; i < 0x20; i++) rom[0x2000 + i] = (uint8_t)(0x40 + i);
    rom[0x1FFE] = 0x00; rom[0x1FFF] = 0xE0; // reset -> $E000 (MPR7 = page 0)
}

// D13: an illegal opcode on a natural path is cut and counted, not followed

static void test_decoder(void) {
    CHECK(dp_huc_length(0x53) == 2, "TAM length");
    CHECK(dp_huc_length(0x03) == 2, "ST0 length");
    CHECK(dp_huc_length(0x73) == 7, "TII length");
    CHECK(dp_huc_length(0xAD) == 3, "LDA abs length");
    CHECK(dp_huc_defined(0xEA), "NOP defined");
}

static void test_bridge(const uint8_t *rom) {
    // a 512-byte copier header is stripped
    uint8_t *h = calloc(1, ROM_SIZE + 512);
    memcpy(h + 512, rom, ROM_SIZE);
    CHECK(dp_pce_init(h, ROM_SIZE + 512), "init with header");
    CHECK(dp_pce_rom_size() == ROM_SIZE, "header stripped: %zu", dp_pce_rom_size());
    free(h);
    CHECK(dp_pce_cpu().pc == 0xE000, "reset vector: %04x", dp_pce_cpu().pc);
    for (int i = 0; i < 40; i++) dp_pce_step(NULL);
    CHECK(dp_pce_mpr(2) == 0x01, "TAM mapped page 1");
    CHECK(dp_pce_rom_index(0x4010) == 0x2010, "rom index through MPR2");
    size_t n = dp_pce_state_size();
    void *s = malloc(n);
    dp_pce_save(s);
    uint64_t a = dp_pce_state_hash();
    for (int i = 0; i < 1000; i++) dp_pce_step(NULL);
    dp_pce_load(s);
    CHECK(dp_pce_state_hash() == a, "snapshot round trip");
    free(s);
    dp_pce_close();
}

static void test_multitap(const uint8_t *rom) {
    CHECK(dp_pce_init(rom, ROM_SIZE), "init");
    dp_pce_input(0x01);                 // pad 1: I
    dp_pce_pad_n(1, 0x02);              // pad 2: II
    dp_pce_pad_n(2, 0x04);              // pad 3: Select
    uint8_t a = dp_pce_pad_port_read();
    dp_pce_multitap(1);
    dp_pce_pad_port_write(0x03);        // SEL+CLR: scan to pad 1
    dp_pce_pad_port_write(0x00);
    uint8_t p1 = dp_pce_pad_port_read();
    CHECK(dp_pce_tap_index() == 0 && (p1 & 0x0F) == (0x0F ^ 0x01), "pad 1 nibble %02x", p1);
    dp_pce_pad_port_write(0x01);        // SEL rises with CLR low: pad 2
    dp_pce_pad_port_write(0x00);
    CHECK(dp_pce_tap_index() == 1, "pad 2 selected");
    uint8_t p2 = dp_pce_pad_port_read();
    CHECK((p2 & 0x0F) == (0x0F ^ 0x02), "pad 2 nibble %02x", p2);
    dp_pce_pad_port_write(0x01); dp_pce_pad_port_write(0x00);
    CHECK(dp_pce_tap_index() == 2 && (dp_pce_pad_port_read() & 0x0F) == (0x0F ^ 0x04), "pad 3");
    dp_pce_pad_port_write(0x02);        // CLR: back to pad 1
    CHECK(dp_pce_tap_index() == 0, "CLR resets the scan");
    dp_pce_multitap(0);
    CHECK(dp_pce_pad_port_read() == a, "adapter off: the plain pad again");
    dp_pce_close();
}


// VCE: a ROM byte stored to the colour-data port is palette data

// index inference: abs,X reads at indexes 0,2,3 of $4100 (gap at 1 declared)
// and 1,3 of the biased base $41FF (gap at 2 declared, element before the
// table and index 0 never declared)

// --jobs 2: the secondary instance plays random sessions while the primary
// drains the power-on forks; the union covers what the serial run covers

static void test_tas_identity(void) {
    extern void dp_sha1(const uint8_t *, size_t, uint8_t[20]);
    uint8_t rom[2048 + 512];
    for (unsigned i = 0; i < sizeof rom; i++) rom[i] = (uint8_t)(i * 5);
    DpPceTas t;
    memset(&t, 0, sizeof t);
    CHECK(dp_pce_tas_identity(&t, rom, sizeof rom) == 3, "a movie without SHA-1 records no identity");
    uint8_t h[20];
    dp_sha1(rom, sizeof rom, h);
    for (int i = 0; i < 20; i++) snprintf(t.sha1 + 2 * i, 3, "%02X", h[i]);
    CHECK(dp_pce_tas_identity(&t, rom, sizeof rom) == 1, "whole-image SHA-1 matches");
    dp_sha1(rom + 512, sizeof rom - 512, h);
    for (int i = 0; i < 20; i++) snprintf(t.sha1 + 2 * i, 3, "%02x", h[i]);
    CHECK(dp_pce_tas_identity(&t, rom, sizeof rom) == 1, "headerless SHA-1 matches");
    rom[900] ^= 1;
    CHECK(dp_pce_tas_identity(&t, rom, sizeof rom) == 2, "a changed ROM is a different ROM");
}

// S6: a decoder called with a zero-page pointer taken from a table; the stream the ROM
// never calls is read through the replay

// S6 across ROM pages: (page, ptr) table; page 3's stream is only in the table

// J1: random sessions restart from checkpoints earlier sessions kept

// G1: the NMI and TIMER vector targets are seeded as roots with --seed-vectors

// G3: --seed-banks enters every ROM page at $4000, reaching code no path calls

// S2 views: a jump leaving its window is resolved to the page observed in the target window

// RAM-code archive: bytes built by immediates in WRAM, then run

// C1 liveness: a section records the hardware blocks its code read (VDC status, pad port)

static void record_psg_read(void *user, uint32_t source, uint16_t addr) {
    unsigned *mask = user;
    if (addr >= 0x8080 && addr < 0x8086 && source == 4096 + (uint32_t)(addr - 0x8000))
        *mask |= 1u << (addr - 0x8080);
}

static void test_cd(void) {
    enum { SECTOR = 2048 };
    uint8_t disc[4 * SECTOR] = {0};
    uint8_t *ipl = disc + SECTOR;
    ipl[2] = 2;
    ipl[3] = 1;
    ipl[5] = 0x40;
    ipl[7] = 0x40;
    memcpy(ipl + 32, "PC Engine CD-ROM SYSTEM", 23);
    const uint8_t boot[] = { 0x20, 0x09, 0xE0, 0xEA }; // JSR CD_READ; NOP
    memcpy(disc + 2 * SECTOR, boot, sizeof boot);
    disc[3 * SECTOR] = 0xA9;
    // PSG index, one-channel descriptor and first stream byte, all in RAM bank $80.
    const uint8_t track[] = {0x82, 0x80, 0x01, 0x85, 0x80, 0xFF};
    memcpy(disc + 2 * SECTOR + 0x80, track, sizeof track);
    CHECK(dp_pce_init(disc, sizeof disc), "boot synthetic CD");
    CHECK(dp_pce_cpu().pc == 0x4000 && dp_pce_rom_index(0x4000) == 2 * SECTOR,
          "IPL entry keeps source offset");
    dp_pce_poke(0x20F8, 1); // AL: one sector
    dp_pce_poke(0x20FA, 1); // BX: unaligned local destination $4801
    dp_pce_poke(0x20FB, 0x48);
    dp_pce_poke(0x20FE, 3); // DL: sector 3
    dp_pce_poke(0x20FF, 1); // DH: local mode
    uint8_t *save = malloc(dp_pce_state_size());
    CHECK(save != NULL, "allocate CD snapshot");
    if (save) dp_pce_save(save);
    CHECK(dp_pce_step(NULL) > 0 && dp_pce_cpu().pc == 0xE009, "JSR reaches System Card");
    CHECK(dp_pce_step(NULL) > 0 && dp_pce_cpu().pc == 0x4003, "CD_READ returns");
    CHECK(dp_pce_peek(0x4801) == 0xA9 && dp_pce_rom_index(0x4801) == 3 * SECTOR,
          "unaligned overlay retains source index");
    uint32_t bytes;
    unsigned channel;
    CHECK(dp_pce_cd_copy(&bytes, &channel) == 3 * SECTOR && bytes == SECTOR,
          "disc copy exposes source and length");
    dp_pce_poke(0x4801, 0xEA);
    CHECK(dp_pce_rom_index(0x4801) < 0, "modified RAM byte loses disc provenance");
    if (save) {
        dp_pce_load(save);
        CHECK(dp_pce_cpu().pc == 0x4000 && dp_pce_rom_index(0x4801) < 0,
              "snapshot restores overlay provenance");
    }
    free(save);

    extern uint8_t pce_bus_read(uint16_t at);
    extern void pce_bus_write(uint16_t at, uint8_t value);
    CHECK(pce_bus_read(0x1AFF) == 0xFF, "Arcade Card absent by default");
    CHECK(dp_pce_cd_arcade_enable(), "allocate Arcade Card RAM");
    CHECK(pce_bus_read(0x1AFF) == 0x51, "Arcade Card identity");
    dp_pce_set_mpr_mask(1u << 3, 0x40);
    pce_bus_write(0x1A07, 1);
    pce_bus_write(0x1A09, 0x11);
    pce_bus_write(0x6000, 0x37);
    pce_bus_write(0x7FFF, 0x92);
    CHECK(pce_bus_read(0x1A42) == 2, "mirrored bank data increments port base");
    CHECK(pce_bus_read(0x1A10) == 0x37, "independent port shares expansion RAM");
    pce_bus_write(0x1A12, 1);
    CHECK(pce_bus_read(0x1A11) == 0x92, "second byte of linear transfer");
    pce_bus_write(0x1AE0, 0x81);
    pce_bus_write(0x1AE4, 1);
    pce_bus_write(0x1AE5, 0xF);
    CHECK(pce_bus_read(0x1AE0) == 0x81 && pce_bus_read(0x1AE1) == 0,
          "signed shift and rotation");
    uint64_t arcade_hash = dp_pce_state_hash();
    save = malloc(dp_pce_state_size());
    CHECK(save != NULL, "allocate Arcade Card snapshot");
    if (save) {
        dp_pce_save(save);
        pce_bus_write(0x1A10, 0);
        CHECK(dp_pce_state_hash() != arcade_hash, "Arcade RAM participates in deduplication");
        dp_pce_load(save);
        CHECK(dp_pce_state_hash() == arcade_hash && pce_bus_read(0x1A10) == 0x92,
              "snapshot restores Arcade RAM and ports");
        free(save);
    }

    // Transfer a sector into the expansion through the System Card API.
    pce_bus_write(0x1A02, 0);
    dp_pce_poke(0x20F8, 1);
    dp_pce_poke(0x20FA, 0x40);
    dp_pce_poke(0x20FF, 2);
    dp_pce_set_pc(0x4000);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && dp_pce_cpu().a == 0,
          "CD_READ streams to Arcade Card bank");
    pce_bus_write(0x1A12, 0);
    CHECK(pce_bus_read(0x1A10) == 0xA9 && pce_bus_read(0x1A03) == 8,
          "Arcade Card receives every disc byte");

    // Exercise READ(6) through the emulated bus, including the ACK handshake.
    pce_bus_write(0x1800, 0);
    CHECK(pce_bus_read(0x1800) == 0xD0, "SCSI command phase");
    const uint8_t command[] = {8, 0, 0, 3, 1, 0};
    for (unsigned i = 0; i < sizeof command; i++) {
        pce_bus_write(0x1801, command[i]);
        pce_bus_write(0x1802, 0x80);
        pce_bus_write(0x1802, 0);
    }
    CHECK(pce_bus_read(0x1800) == 0xC8, "SCSI data phase");
    CHECK(pce_bus_read(0x1808) == 0xA9 && pce_bus_read(0x1808) == 0,
          "SCSI data port advances through sector");
    for (unsigned i = 2; i < SECTOR; i++) (void)pce_bus_read(0x1808);
    CHECK(pce_bus_read(0x1800) == 0xD8 && pce_bus_read(0x1801) == 0, "SCSI good status");
    pce_bus_write(0x1802, 0x80);
    pce_bus_write(0x1802, 0);
    CHECK(pce_bus_read(0x1800) == 0xF8 && pce_bus_read(0x1801) == 0, "SCSI command complete");
    pce_bus_write(0x1802, 0x80);
    pce_bus_write(0x1802, 0);
    CHECK(pce_bus_read(0x1800) == 0, "SCSI bus free");

    // Restart READ(6) and let the ADPCM DMA consume one whole sector.
    pce_bus_write(0x1800, 0x81);
    for (unsigned i = 0; i < sizeof command; i++) {
        pce_bus_write(0x1801, command[i]);
        pce_bus_write(0x1802, 0x80);
        pce_bus_write(0x1802, 0);
    }
    pce_bus_write(0x1808, 0);
    pce_bus_write(0x1809, 0);
    pce_bus_write(0x180D, 2);
    pce_bus_write(0x180B, 1);
    CHECK((pce_bus_read(0x180C) & 4) != 0, "ADPCM DMA reports active");
    dp_pce_poke(0x41F0, 0x80);
    dp_pce_poke(0x41F1, 0xFE);
    dp_pce_set_pc(0x41F0);
    for (unsigned i = 0; i < 40000 && (pce_bus_read(0x180B) & 3); i++)
        if (!dp_pce_step(NULL)) break;
    CHECK((pce_bus_read(0x180C) & 4) == 0 && pce_bus_read(0x1800) == 0xD8,
          "ADPCM DMA terminates at SCSI status");
    pce_bus_write(0x180D, 8);
    CHECK(pce_bus_read(0x180A) == 0xA9, "timed ADPCM DMA copies the disc payload");

    const uint8_t psg_call[] = {0x20, 0xD8, 0xE0}; // JSR PSG_BIOS
    for (unsigned i = 0; i < sizeof psg_call; i++) dp_pce_poke(0x4020 + i, psg_call[i]);
    dp_pce_set_pc(0x4020);
    dp_pce_poke(0x20F8, 0x80);
    dp_pce_poke(0x20F9, 0x85);
    dp_pce_poke(0x20FF, 3); // PSG_BANK
    CHECK(dp_pce_step(NULL) && dp_pce_cpu().pc == 0xE0D8, "JSR reaches PSG BIOS");
    CHECK(dp_pce_step(NULL) && dp_pce_cpu().pc == 0x4023, "PSG bank registration returns");
    dp_pce_set_pc(0x4020);
    dp_pce_poke(0x20FF, 12); // PSG_MSTAT
    CHECK(dp_pce_step(NULL) && dp_pce_cpu().pc == 0xE0D8, "JSR reaches PSG status");
    CHECK(!dp_pce_step(NULL), "strict HLE stops at unmodeled PSG status");
    dp_pce_cd_hle_config(0, 1);
    CHECK(dp_pce_step(NULL) && dp_pce_cpu().pc == 0x4023 && !dp_pce_cpu().a,
          "coverage profile returns idle PSG status");
    unsigned track_reads = 0;
    const DpPceObserver track_observer = { .user = &track_reads, .rom_read = record_psg_read };
    dp_pce_observe(&track_observer);
    dp_pce_set_pc(0x4020);
    dp_pce_poke(0x20F8, 0x80);
    dp_pce_poke(0x20F9, 0x80);
    dp_pce_poke(0x20FF, 4); // PSG_TRACK
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL), "PSG track table registration");
    dp_pce_set_pc(0x4020);
    dp_pce_poke(0x20F8, 0);
    dp_pce_poke(0x20FF, 11); // PSG_PLAY: sound zero
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && track_reads == 0x3F,
          "PSG shortcut observes the index, descriptor and first channel byte");
    dp_pce_observe(NULL);

    // EX_COLORCMD uploads memory on even commands and counts 32-byte palettes.
    dp_pce_poke(0x4021, 0xE4);
    dp_pce_poke(0x221F, 2);
    dp_pce_poke(0x2220, 0x00);
    dp_pce_poke(0x2221, 0x23);
    dp_pce_poke(0x2222, 1);
    dp_pce_poke(0x231E, 0xAB);
    dp_pce_poke(0x231F, 1);
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_peek(0x221F),
          "palette upload consumes the command");
    pce_bus_write(0x0402, 15);
    pce_bus_write(0x0403, 0);
    CHECK(pce_bus_read(0x0404) == 0xAB && (pce_bus_read(0x0405) & 1),
          "palette upload reaches the sixteenth color");

    dp_pce_poke(0x4021, 0xAE); // JSR EX_SETWRT
    dp_pce_set_a(0);
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL), "EX_SETWRT returns");
    pce_bus_write(2, 0x34);
    pce_bus_write(3, 0x12);
    CHECK(dp_pce_peek(0x20F7) == 2 && dp_pce_vram_bytes()[0] == 0x34 &&
          dp_pce_vram_bytes()[1] == 0x12, "EX_SETWRT selects the VRAM data port");

    dp_pce_poke(0x4021, 0x7B); // JSR EX_VSYNC
    dp_pce_set_pc(0x4020);
    dp_pce_set_flags(4); // IRQs disabled on entry
    for (unsigned i = 0; i < 1024 && dp_pce_cpu().pc != 0x4023; i++)
        if (!dp_pce_step(NULL)) break;
    CHECK(dp_pce_cpu().pc == 0x4023 && dp_pce_peek(0x2241) != 0,
          "EX_VSYNC enables IRQs and waits for the BIOS vblank counter");

    // A data track followed by one stereo audio sector.
    uint8_t audio[44 + 2352] = {
        'D', 'P', 'P', 'C', 'E', 'A', 'U', '1', 2, 0, 0, 0,
        1, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0,
        2, 0, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0, 44, 0, 0, 0
    };
    for (unsigned i = 44; i < sizeof audio; i += 4) {
        audio[i + 1] = 0x20;
        audio[i + 3] = 0xE0;
    }
    CHECK(!dp_pce_cd_audio_attach(audio, sizeof audio - 1), "reject truncated audio sector");
    CHECK(dp_pce_cd_audio_attach(audio, sizeof audio), "attach matching CD audio");
    // The NEC directory command has a ten-byte CDB and returns the track range.
    pce_bus_write(0x1800, 0x81);
    for (unsigned i = 0; i < 10; i++) {
        pce_bus_write(0x1801, i ? 0 : 0xDE);
        pce_bus_write(0x1802, 0x80);
        pce_bus_write(0x1802, 0);
    }
    CHECK(pce_bus_read(0x1808) == 1 && pce_bus_read(0x1808) == 2 &&
          pce_bus_read(0x1800) == 0xD8, "SCSI directory reply lists both tracks");
    for (unsigned i = 0; i < 2; i++) {
        pce_bus_write(0x1802, 0x80);
        pce_bus_write(0x1802, 0);
    }
    dp_pce_poke(0x4021, 0x12); // JSR CD_PLAY
    dp_pce_poke(0x20F8, 2);
    dp_pce_poke(0x20FB, 0x80);
    dp_pce_poke(0x20FF, 0xC3); // Through leadout, async normal playback.
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_cpu().a, "play audio track by number");
    int16_t pcm[2];
    for (unsigned i = 0; i < 32; i++) {
        dp_pce_set_pc(0x4003); // NOP
        dp_pce_step(NULL);
    }
    dp_pce_audio_s16(pcm, 1, 44100);
    CHECK(pcm[0] > 5000 && pcm[1] < -5000, "CD sector reaches the stereo mixer");
    dp_pce_poke(0x4021, 0x18); // JSR CD_PAUSE
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL), "pause CD playback");

    pce_bus_write(0x1808, 0);
    pce_bus_write(0x1809, 0);
    pce_bus_write(0x180D, 3);
    for (unsigned i = 0; i < 128; i++) pce_bus_write(0x180A, 0x77);
    pce_bus_write(0x180D, 8);
    pce_bus_write(0x1808, 128);
    pce_bus_write(0x180D, 0x10);
    pce_bus_write(0x180E, 15);
    pce_bus_write(0x180D, 0x40);
    CHECK(pce_bus_read(0x180C) & 8, "ADPCM playback starts at the port");
    for (unsigned i = 0; i < 330; i++) {
        dp_pce_set_pc(0x4003);
        dp_pce_step(NULL);
    }
    dp_pce_audio_s16(pcm, 1, 44100);
    CHECK(pcm[0] > 100 && pcm[0] == pcm[1], "decoded ADPCM reaches both channels");
    pce_bus_write(0x180D, 0);
    CHECK(!(pce_bus_read(0x180C) & 8), "ADPCM playback stops at the port");

    dp_pce_poke(0x4021, 0x3F); // JSR AD_CPLAY
    dp_pce_poke(0x20F8, 1);
    dp_pce_poke(0x20F9, 0);
    dp_pce_poke(0x20FA, 0);
    dp_pce_poke(0x20FC, 0);
    dp_pce_poke(0x20FD, 0);
    dp_pce_poke(0x20FE, 3);
    dp_pce_poke(0x20FF, 15);
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_cpu().a, "start streamed ADPCM");
    unsigned streamed = 0;
    for (unsigned i = 0; i < 256; i++) {
        dp_pce_set_pc(0x4003);
        dp_pce_step(NULL);
        unsigned source = dp_pce_cd_copy(&bytes, &channel);
        if (source == 3 * SECTOR && bytes == SECTOR) streamed++;
    }
    CHECK(streamed == 1, "ADPCM stream attributes its source sector once");
    pce_bus_write(0x180D, 0);

    // Store a file with an offset, import the raw BRAM again and read it back.
    const uint8_t fcb[12] = {1, 0, 'T', 'E', 'S', 'T'};
    for (unsigned i = 0; i < sizeof fcb; i++) dp_pce_poke(0x2300 + i, fcb[i]);
    dp_pce_poke(0x20F8, 0);
    dp_pce_poke(0x20F9, 0x23);
    dp_pce_poke(0x20FA, 0x40);
    dp_pce_poke(0x20FB, 0x23);
    dp_pce_poke(0x20FC, 2);
    dp_pce_poke(0x20FD, 0);
    dp_pce_poke(0x20FE, 1);
    dp_pce_poke(0x20FF, 0);
    dp_pce_poke(0x2340, 0x15);
    dp_pce_poke(0x2341, 0xD3);
    dp_pce_poke(0x4021, 0x51); // JSR BM_WRITE
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_cpu().a, "write a BRAM file");
    uint8_t bram[2048];
    CHECK(dp_pce_cd_bram(bram, sizeof bram, 0) == sizeof bram &&
          !memcmp(bram, "HUBM", 4) && bram[0x20] == 0 &&
          bram[0x21] == 0x15 && bram[0x22] == 0xD3, "export BIOS-compatible BRAM");
    dp_pce_poke(0x4021, 0x54); // JSR BM_DELETE
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_cpu().a, "delete a BRAM file");
    CHECK(dp_pce_cd_bram(bram, sizeof bram, 1) == sizeof bram, "import BRAM");
    dp_pce_poke(0x20FA, 0x50);
    dp_pce_poke(0x4021, 0x4E); // JSR BM_READ
    dp_pce_set_pc(0x4020);
    CHECK(dp_pce_step(NULL) && dp_pce_step(NULL) && !dp_pce_cpu().a &&
          dp_pce_peek(0x2350) == 0x15 && dp_pce_peek(0x2351) == 0xD3, "read a restored BRAM file");

    // A short picture beginning below row 30 overflows the reference crop.
    pce_bus_write(0, 5);
    pce_bus_write(2, 0x80);
    pce_bus_write(0, 11);
    pce_bus_write(2, 23);
    pce_bus_write(0, 12);
    pce_bus_write(2, 2);
    pce_bus_write(3, 56);
    pce_bus_write(0, 13);
    pce_bus_write(2, 143);
    pce_bus_write(3, 0);
    dp_pce_poke(0x4030, 0x80); // BRA $4030
    dp_pce_poke(0x4031, 0xFE);
    dp_pce_set_pc(0x4030);
    dp_pce_watch_enable(1);
    for (unsigned frame = 0; frame < 2; frame++) {
        int complete = 0;
        while (!complete && dp_pce_step(&complete)) {}
        CHECK(complete, "short picture finishes a frame");
    }
    static uint32_t pixels[352 * 262];
    int w, h;
    CHECK(!dp_pce_render(pixels, 352 * 262, &w, &h) &&
          dp_pce_render_visible(pixels, 352 * 262, &w, &h) && w == 192 && h == 144,
          "visible renderer returns the entire short picture");
    // The game can change VDW during the top border, after the frame-start latch.
    unsigned cycles = 0;
    unsigned border_cycles = dp_pce_cpu().speed ? 8 * 455 : 8 * 114;
    while (cycles < border_cycles) {
        unsigned spent = dp_pce_step(NULL);
        if (!spent) break;
        cycles += spent;
    }
    pce_bus_write(0, 11);
    pce_bus_write(2, 63);
    pce_bus_write(0, 13);
    pce_bus_write(2, 142);
    int complete = 0;
    while (!complete && dp_pce_step(&complete)) {}
    CHECK(complete && dp_pce_render_visible(pixels, 352 * 262, &w, &h) && w == 512 && h == 143,
          "visible renderer excludes the blank line after an in-frame VDW change");
    dp_pce_watch_enable(0);

    dp_pce_cd_hle_config(0, 0);
    dp_pce_close();
    static uint8_t bios[0x40000];
    bios[0x1FFE] = 0x09;
    bios[0x1FFF] = 0xE0;
    bios[0x0009] = 0xA9;
    bios[0x000A] = 0x42;
    CHECK(dp_pce_cd_init_bios(disc, sizeof disc, bios, sizeof bios), "attach native System Card");
    CHECK(dp_pce_cpu().pc == 0xE009 && dp_pce_step(NULL) && dp_pce_cpu().a == 0x42 &&
          dp_pce_rom_index(0xE009) < 0, "native BIOS executes and stays outside the disc map");
    dp_pce_close();
}

int main(void) {
    uint8_t *rom = malloc(ROM_SIZE);
    build(rom);
    test_decoder();
    test_bridge(rom);
    test_multitap(rom);
    test_tas_identity();
    test_cd();
    free(rom);
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("pce: ok\n");
    return 0;
}
