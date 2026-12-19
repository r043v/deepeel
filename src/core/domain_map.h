// domain_map.h: how a machine declares the state a capture records.  The machine says WHAT it has — named fields and runs of memory, with
// their address and size — once, at start-up; deepeel does the rest: it compiles the declaration into a gather plan (adjacent fields merge
// into one memcpy, a domain that is one run of little-endian memory is exposed in place with no copy at all, byte order and width
// narrowing are applied here), and it keeps the field names so a differing byte can be reported as "m68k_regs.pc+1" and not as an offset.
// A machine writes no encoder, no scratch buffer, no little-endian helper.
//
//   DpDomainMap *map = dp_dm_new();
//   DpDm *z = dp_dm_domain(map, "m68k_regs");
//   dp_dm_pre(z, refresh_regs, ctx);                 // optional: fills the scratch struct the fields point into (once per capture)
//   dp_dm_array(z, "d", regs.d, 4, 8);               // 8 u32 values
//   dp_dm_field(z, "sr", &regs.sr, 2, 2);            // stored on 2 bytes (host value of any width, low bytes kept)
//   dp_dm_bytes(dp_dm_domain(map, "wram"), "ram", ram, sizeof ram);   // zero copy
//   dp_dm_when(z, &capture_wanted);                  // the domain exists only while the flag is non-zero
//
// Pointers must stay valid for the life of the map (machine storage or a scratch struct); `dp_dm_bytes_at` reads the pointer through one
// level of indirection at capture time (a buffer that moves: the current picture).  A domain whose size changes (event rows) ends with
// `dp_dm_bytes_var`.  The stored byte order is little-endian unless dp_dm_order says otherwise.
#ifndef DP_DOMAIN_MAP_H
#define DP_DOMAIN_MAP_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

typedef struct DpDomainMap DpDomainMap;
typedef struct DpDm DpDm;
struct DpDomain;
struct DpTypes;

DpDomainMap *dp_dm_new(void);
void dp_dm_free(DpDomainMap *map);
DpDm *dp_dm_domain(DpDomainMap *map, const char *name);   // the domain of that name (created on first use; declaration order is capture order)

void dp_dm_order(DpDm *z, int big_endian);                                          // byte order of the multi-byte fields declared after (default little)
int dp_dm_field(DpDm *z, const char *name, const void *p, unsigned src_width, unsigned dst_width);   // one value; widths 1..8
int dp_dm_array(DpDm *z, const char *name, const void *p, unsigned width, unsigned count);           // `count` values of `width` bytes, contiguous
int dp_dm_strided(DpDm *z, const char *name, const void *p, unsigned src_width, unsigned dst_width,
                  unsigned count, unsigned stride);                                  // the same member of `count` structs `stride` bytes apart
int dp_dm_bytes(DpDm *z, const char *name, const void *p, uint32_t len);            // a raw run of memory
int dp_dm_bytes_at(DpDm *z, const char *name, const void *const *pp, uint32_t len); // a raw run whose address is read at capture time (*pp may be NULL: absent)
int dp_dm_bytes_var(DpDm *z, const char *name, const void *const *pp, const size_t *len);   // a run whose address and length are read at capture time (last item; empty: the domain is absent)
// Dynamic sources: the machine hands over a callback instead of a fixed address, so what is recorded can change from frame to frame
// (a buffer that moves or grows, a value computed on demand, a state living behind an accessor).  Both are called at capture time, after the
// domain's pre hook, only when the domain is wanted.
typedef size_t (*DpDmFill)(void *ctx, uint8_t *dst, size_t len);       // writes up to `len` bytes into deepeel's buffer; returns the count written (the rest is zero)
typedef const void *(*DpDmView)(void *ctx, size_t *len);               // returns the bytes where they are (NULL or *len == 0: absent); recorded in place when alone
int dp_dm_fill(DpDm *z, const char *name, uint32_t len, DpDmFill fn, void *ctx);   // a field of exactly `len` bytes the callback writes
int dp_dm_view(DpDm *z, const char *name, DpDmView fn, void *ctx);                 // a variable-length run the callback points at (last item)
int dp_dm_pad(DpDm *z, unsigned n);                                                 // n zero bytes (a reserved field)
void dp_dm_pre(DpDm *z, int (*fn)(void *), void *ctx);                              // called before the domain is read (returns 0: the capture fails); the same (fn, ctx) runs once per capture
void dp_dm_after(DpDomainMap *map, void (*fn)(void *), void *ctx);                  // called once the frame is recorded (reset per-frame accumulators)
int dp_dm_failed(const DpDomainMap *map);                                            // a pre hook failed since the last dp_dm_after
void dp_dm_tag(DpDm *z, const char *classes, int level);                           // classes ("cd,irq") and relevance level (DP_LV_*, select.h) used by the selector: `--capture .cd`, `#notice`
typedef struct { const char *domain, *classes; int level; } DpDmTag;
void dp_dm_tags(DpDomainMap *map, const DpDmTag *tags, unsigned n);                 // tag a declared platform's domains from one table (names not declared are skipped)
void dp_dm_keep_empty(DpDm *z);                                                     // an empty variable-length domain is still recorded (a zero-length block)
void dp_dm_unless(DpDm *z, const int *flag);                                        // absent while *flag != 0
int *dp_dm_aligned(DpDomainMap *map);                                                // 1 while the capture being written is aligned (the writer sets it): lets a machine keep a legacy layout
void dp_dm_when(DpDm *z, const int *flag);                                          // present only while *flag != 0

// The capture side: the domains present now, assembled where needed.  `wanted` (may be NULL) skips the domains nobody reads.  Data stays
// valid until the next call.  Returns the count (at most max).
unsigned dp_dm_domains(DpDomainMap *map, struct DpDomain *out, unsigned max, int (*wanted)(const char *));
void dp_dm_done(DpDomainMap *map);   // the frame is recorded: runs the after hook

// A machine that only lists its areas (`domains`, `events` of DpMachine) needs no map of its own: this builds one from them.  NULL when it has neither.
struct DpMachine;
DpDomainMap *dp_dm_adopt(struct DpMachine *m);
DpDm *dp_dm_machine_events(DpDomainMap *map, struct DpMachine *m);   // adds the "events" domain (the machine's `events` rows, 16 bytes each); NULL without `events`

// Typed contents (typemap.h): the text of the declarations (#base/#type/#f/#at lines) of what the bytes of the domains are.  Kept by the map,
// written by dp_dm_describe (the `.map` sidecar and the DSY4 header) and read back by the comparators.  Returns the declarations kept.
int dp_dm_types(DpDomainMap *map, const char *text);
const struct DpTypes *dp_dm_types_of(const DpDomainMap *map);

// Readable names: the layout as text ("domain<TAB>offset<TAB>length<TAB>field") for a sidecar file, and the lookup over it.
int dp_dm_describe(const DpDomainMap *map, FILE *out);
typedef struct DpDmNames DpDmNames;
DpDmNames *dp_dm_names_load(const char *path);                                      // NULL when there is no sidecar
DpDmNames *dp_dm_names_parse(const char *text);                                    // the same, from the text (a DSY4 header's meta)
const struct DpTypes *dp_dm_names_types(const DpDmNames *n);                       // the typed contents the sidecar declared (NULL: none)
const char *dp_dm_names_at(const DpDmNames *n, const char *domain, uint32_t offset, uint32_t *field_off);   // the field holding the byte, or NULL
void dp_dm_names_free(DpDmNames *n);
#endif
