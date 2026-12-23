// typemap.h: typed contents of a domain.  A domain is bytes; this says what the bytes ARE: a register with named bit fields, a record
// repeated N times (a VDP1 command table, a sprite list), at a given offset of the domain, with the bus address the domain starts at and an
// access class per placement.  One declaration serves everything that reports a byte: the capture comparator ("TVMD.DISP 0->1"), the
// event comparator (regw to 0x25f80000 is "vdp2reg.TVMD"), `desync info`, and the DSY4 header, which carries these lines so a capture
// describes itself.  The declaration is plain text, one line per item (the `.map` sidecar and the DSY4 meta hold the very same lines):
//
//   #base <domain> <bus address>                              the address of the domain's first byte
//   #type <name> <size>                                        a record of <size> bytes (stored in bus order: big-endian words)
//   #f <name> <byteoff> <wordsize> <lo> <width> [level]        a field: bits lo..lo+width-1 of the big-endian word of <wordsize> bytes at
//                                                              <byteoff> in the record; level = trace..error (default info)
//   #at <domain> <offset> <name> <type> <count> <stride> <access>   <count> records of <type>, <stride> bytes apart (0: back to back),
//                                                              access: cfg (configuration), vol (volatile status), w1c (write 1 to clear), ro
//
// A machine hands over its text with dp_dm_types(map, text) (the table can be generated from its memory-map headers, tools/memmap2regs.py).
#ifndef DP_TYPEMAP_H
#define DP_TYPEMAP_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
typedef struct DpTypes DpTypes;
DpTypes *dp_types_new(void);
void dp_types_free(DpTypes *t);
int dp_types_line(DpTypes *t, const char *line);       // one line; 1 when it was a declaration (and valid), 0 otherwise
int dp_types_text(DpTypes *t, const char *text);       // every line of a text; returns the number of declarations kept
int dp_types_emit(const DpTypes *t, FILE *out);        // the declarations as text (the same format)
unsigned dp_types_count(const DpTypes *t);             // placements
// "TVMD.DISP 0->1": what a differing byte of a domain is.  a / b are the bytes of the whole domain on each side (b may be NULL: names only).
const char *dp_types_label(const DpTypes *t, const char *domain, uint32_t off, const uint8_t *a, const uint8_t *b, uint32_t len, char *buf, size_t cap);
// "vdp2reg.TVMD": what a bus address is (NULL when no placement covers it); *access gets the class when not NULL
const char *dp_types_addr(const DpTypes *t, uint32_t bus, char *buf, size_t cap, const char **access);
void dp_types_register(const char *platform, const char *text);   // `text` must stay valid
const char *dp_platform_types(const char *platform);   // the declarations known for a platform ("saturn"), or NULL
#endif
