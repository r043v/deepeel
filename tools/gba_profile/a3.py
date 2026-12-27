"""Instrument a fresh copy of the M1 GBA export."""
from pathlib import Path

def edit(path, replacements):
    file = Path(path)
    source = file.read_text()
    for old, new in replacements:
        assert source.count(old) == 1, old
        source = source.replace(old, new)
    file.write_text('#include <stdio.h>\n' + source)

edit('aot/game.part002.c', [
    ('thumb_8808(cpu, 0x0809e36cu);', '''
            fprintf(stderr, "L %u %08x %08x %x %u %u %u %u\\n",
                    g->now, cpu->r[1], cpu->r[2], cpu->r[3],
                    gba_eeprom_selected(g, cpu->r[1]), g->eeprom_read,
                    g->eeprom_busy, g->eeprom_ready);
            thumb_8808(cpu, 0x0809e36cu);
            fprintf(stderr, "R %u %u\\n", g->now, cpu->r[0]);'''),
    ('thumb_7810(cpu, 0x0809e374u);', '''
            thumb_7810(cpu, 0x0809e374u);
            fprintf(stderr, "B %u %08x %u\\n", g->now, cpu->r[2], cpu->r[0]);'''),
    ('goto at_0809e36c;', 'fprintf(stderr, "T %u\\n", g->now); goto at_0809e36c;')
])
edit('gba/runtime/gba_save.c', [
    ('if (!g->eeprom_read) {', '''fprintf(stderr, "E %u %u %u %u\\n", g->now,
            g->eeprom_read, g->eeprom_busy, g->eeprom_ready);
    if (!g->eeprom_read) {''')
])
