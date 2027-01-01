/* META, 32-bit p8rt headers. Observe completed calls, including retry after GC. */
static unsigned mem_floor, mem_stack, mem_capacity, mem_top, mem_heap, mem_units;
static unsigned mem_lo, mem_hi, mem_imm, mem_buf, mem_gc, mem_count, mem_init_pc, mem_started;
static unsigned mem_sp = 0x20008000, mem_vals, mem_used, mem_peak, mem_live, mem_gcs;
static unsigned mem_alloc_return, mem_gc_return, mem_blocks[8], mem_bytes[8];

static unsigned mem_word(unsigned addr) {
    unsigned v;
    if (addr < 0x20000000 || addr > 0x20007ffc || (addr & 3)) exit(10);
    memcpy(&v, sram + (addr - 0x20000000), 4);
    return v;
}

static void memory_init(void) {
    FILE *f = fopen("memory.in", "r");
    if (!f || fscanf(f, "%x%x%x%x%x%x%x%x%x%x%x%x%x", &mem_floor, &mem_stack, &mem_capacity,
                     &mem_top, &mem_heap, &mem_units, &mem_lo, &mem_hi, &mem_imm, &mem_buf,
                     &mem_gc, &mem_count, &mem_init_pc) != 13) exit(11);
    fclose(f);
}

/* Check the incremental accounting against both regions, excluding free holes. */
static unsigned memory_scan(void) {
    unsigned low = mem_word(mem_hi), high = mem_word(mem_lo), used = 0;
    if (low > high || high > mem_units) exit(12);
    for (unsigned region = 0; region < 2; region++) {
        unsigned end = region ? mem_units : low;
        for (unsigned i = region ? high : 0; i < end;) {
            unsigned h = mem_word(mem_heap + 4*i), n = h & 16383;
            if (!n || n > end - i) exit(13);
            if ((h >> 14) & 7) used += 4*n;
            i += n;
        }
    }
    return used;
}

static inline void memory_step(unsigned pc) {
    if (regs[13] < mem_sp) mem_sp = regs[13];
    if (pc == mem_init_pc) mem_started = 1;
    if (!mem_started) return;
    unsigned top = mem_word(mem_top);
    if (top) {
        unsigned depth = top - mem_stack;
        if (depth > mem_capacity || depth % 8) { fprintf(stderr, "top=%x pc=%x\n", top, pc); exit(14); }
        if (depth > mem_vals) mem_vals = depth;
    }
    if (pc == mem_imm || pc == mem_buf) {
        if (mem_alloc_return) exit(15);
        mem_alloc_return = regs[14] & ~1u;
    } else if (pc == mem_alloc_return && mem_alloc_return) {
        unsigned h = mem_word(regs[0] - 4), kind = (h >> 14) & 7, bytes = 4*(h & 16383);
        if (!kind || !bytes) exit(16);
        mem_blocks[kind]++;
        mem_bytes[kind] += bytes;
        mem_used += bytes;
        if (mem_used > mem_peak) mem_peak = mem_used;
        mem_alloc_return = 0;
    } else if (pc == mem_gc) {
        if (mem_gc_return || memory_scan() != mem_used) exit(17);
        mem_gc_return = regs[14] & ~1u;
    } else if (pc == mem_gc_return && mem_gc_return) {
        mem_gcs++;
        mem_used = memory_scan();
        if (mem_used > mem_live) mem_live = mem_used;
        mem_gc_return = 0;
    }
}

static void memory_finish(void) {
    if (mem_gc_return || mem_alloc_return || mem_gcs != mem_word(mem_count) ||
        memory_scan() != mem_used || mem_sp < mem_floor || !mem_vals || !mem_peak) exit(18);
    FILE *f = fopen("memory.out", "w");
    if (!f) exit(19);
    fprintf(f, "%u %u %u %u %u %u %u %u", 0x20008000 - mem_sp, mem_sp - mem_floor,
            mem_vals / 8, mem_capacity / 8, mem_peak, mem_units * 4, mem_gcs, mem_live);
    for (unsigned i = 1; i <= 7; i++) fprintf(f, " %u %u", mem_blocks[i], mem_bytes[i]);
    if (fclose(f)) exit(19);
}
