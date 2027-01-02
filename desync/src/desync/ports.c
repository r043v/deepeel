// desync ports A.txt B.txt [--context N] [--names NA,NB]
// First divergence of two mailbox exchanges between a CPU and another processor (sound driver, coprocessor),
// whatever the timing of each side.  One event per line, other lines ignored, f= (frame) optional:
//   W ... p=<port> v=<hex>   the CPU writes a port
//   R ... p=<port> v=<hex>   the CPU reads a port
//   S ... p=<port> v=<hex>   the other processor writes a port
//   L ... p=<port> v=<hex>   the other processor clears a port it never read: the CPU's write is lost
// Only what does not depend on the clocks is compared: the CPU's writes in order, the successive distinct
// values it reads on each port while waiting for the next write, and the successive distinct values the
// other processor answers on each port.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PORTS = 16 };
typedef struct { unsigned char kind, port; unsigned value, frame; } Ev;
typedef struct { Ev *e; size_t n, cap; } Evs;

static int add(Evs *s, Ev e) {
    if (s->n == s->cap) {
        const size_t cap = s->cap ? s->cap * 2 : 4096;
        Ev *p = realloc(s->e, cap * sizeof *p);
        if (!p) return 0;
        s->e = p; s->cap = cap;
    }
    s->e[s->n++] = e;
    return 1;
}
static const char *field(const char *line, const char *name) {
    const size_t len = strlen(name);
    for (const char *p = line; (p = strstr(p, name)) != NULL; p += len)
        if (p > line && p[-1] == ' ') return p + len;
    return NULL;
}
// w: CPU writes; r: CPU reads, kept when the value of the port changes or a write came in between; s: answers
static int load(const char *path, Evs *w, Evs *r, Evs *s, Evs *lost) {
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 0; }
    char line[512];
    long long last_r[PORTS], last_s[PORTS];
    for (int i = 0; i < PORTS; i++) last_r[i] = last_s[i] = -1;
    int ok = 1;
    while (ok && fgets(line, sizeof line, f)) {
        if (!line[0] || !strchr("WRSL", line[0]) || line[1] != ' ') continue;
        const char *p = field(line, "p="), *v = field(line, "v="), *fr = field(line, "f=");
        if (!p || !v || !isdigit((unsigned char)*p) || !isxdigit((unsigned char)*v)) continue;
        const unsigned long port = strtoul(p, NULL, 10);
        if (port >= PORTS) continue;
        Ev e = { (unsigned char)line[0], (unsigned char)port, (unsigned)strtoul(v, NULL, 16),
                 fr ? (unsigned)strtoul(fr, NULL, 10) : 0 };
        if (e.kind == 'W') {
            ok = add(w, e);
            for (int i = 0; i < PORTS; i++) last_r[i] = -1;
        } else if (e.kind == 'L') {
            ok = add(lost, e);
        } else if (e.kind == 'R') {
            if (last_r[port] == (long long)e.value) continue;
            last_r[port] = e.value;
            e.frame = (unsigned)w->n;   // the write it follows
            ok = add(r, e);
        } else {
            if (last_s[port] == (long long)e.value) continue;
            last_s[port] = e.value;
            ok = add(s, e);
        }
    }
    fclose(f);
    return ok;
}
static void reads_after(const Evs *r, size_t writes, const char *name) {
    printf("  read by the CPU before its next write, %s:", name);
    for (unsigned port = 0; port < PORTS; port++) {
        size_t n = 0;
        for (size_t i = 0; i < r->n; i++)
            if (r->e[i].port == port && r->e[i].frame == writes) {
                if (!n) printf(" p%u", port);
                if (n++ < 12) printf(" %02x", r->e[i].value);
            }
        if (n > 12) printf(" (+%zu)", n - 12);
    }
    printf("\n");
}

int dp_desync_ports(int argc, char **argv) {
    const char *path[2] = { NULL, NULL };
    char names[2][64] = { "A", "B" };
    long ctx = 4;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atol(argv[++i]);
        else if (!strcmp(argv[i], "--names") && i + 1 < argc) {
            char *s = argv[++i], *c = strchr(s, ',');
            snprintf(names[0], 64, "%.*s", c ? (int)(c - s) : 63, s);
            if (c) snprintf(names[1], 64, "%s", c + 1);
        } else if (argv[i][0] != '-' && !path[0]) path[0] = argv[i];
        else if (argv[i][0] != '-' && !path[1]) path[1] = argv[i];
        else { fprintf(stderr, "desync ports: unknown option %s\n", argv[i]); return 2; }
    }
    if (!path[1]) { fprintf(stderr, "usage: desync ports A.txt B.txt [--context N] [--names NA,NB]\n"); return 2; }
    Evs w[2] = {{0}}, r[2] = {{0}}, s[2] = {{0}}, lost[2] = {{0}};
    int result = 2;
    for (int k = 0; k < 2; k++) {
        if (!load(path[k], &w[k], &r[k], &s[k], &lost[k])) goto done;
        printf("%s: %zu CPU writes, %zu answer changes\n", names[k], w[k].n, s[k].n);
    }
    if (!w[0].n && !s[0].n) { fprintf(stderr, "desync ports: no port event in %s\n", path[0]); goto done; }
    result = 0;
    for (int k = 0; k < 2; k++)
        if (lost[k].n)
            printf("%s: %zu write(s) LOST, cleared unread; first p%u %02x (frame %u)\n", names[k], lost[k].n,
                   lost[k].e[0].port, lost[k].e[0].value, lost[k].e[0].frame);
    if (lost[0].n != lost[1].n) result = 1;
    size_t n = w[0].n < w[1].n ? w[0].n : w[1].n, d = 0;
    while (d < n && w[0].e[d].port == w[1].e[d].port && w[0].e[d].value == w[1].e[d].value) d++;
    if (d == w[0].n && d == w[1].n) printf("\nCPU writes: identical over %zu\n", d);
    else {
        result = 1;
        printf("\nCPU WRITES DIVERGE after %zu identical\n", d);
        for (size_t q = d > (size_t)(ctx > 0 ? ctx : 0) ? d - (size_t)ctx : 0; q < d; q++)
            printf("  = p%u %02x (frame %u)\n", w[0].e[q].port, w[0].e[q].value, w[0].e[q].frame);
        for (int k = 0; k < 2; k++)
            if (d < w[k].n) printf("  %s: p%u %02x (frame %u)\n", names[k], w[k].e[d].port, w[k].e[d].value, w[k].e[d].frame);
            else printf("  %s: writes nothing more\n", names[k]);
        for (int k = 0; k < 2; k++) reads_after(&r[k], d, names[k]);
    }
    for (unsigned port = 0; port < PORTS; port++) {
        size_t i = 0, j = 0, same = 0;
        for (;;) {
            while (i < s[0].n && s[0].e[i].port != port) i++;
            while (j < s[1].n && s[1].e[j].port != port) j++;
            if (i >= s[0].n || j >= s[1].n || s[0].e[i].value != s[1].e[j].value) break;
            i++; j++; same++;
        }
        if (i >= s[0].n && j >= s[1].n) continue;
        result = 1;
        printf("answers on p%u diverge after %zu identical values:", port, same);
        if (i < s[0].n) printf(" %s %02x (frame %u),", names[0], s[0].e[i].value, s[0].e[i].frame);
        else printf(" %s ends,", names[0]);
        if (j < s[1].n) printf(" %s %02x (frame %u)\n", names[1], s[1].e[j].value, s[1].e[j].frame);
        else printf(" %s ends\n", names[1]);
    }
done:
    for (int k = 0; k < 2; k++) { free(w[k].e); free(r[k].e); free(s[k].e); free(lost[k].e); }
    return result;
}
