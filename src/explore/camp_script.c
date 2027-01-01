#include "camp_script.h"
#include "camp_trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[CAMP_CMD_KINDS] = { "resize", "tile", "key", "close", "button", "click" };

const char *dp_script_name(int kind) { return kind >= 0 && kind < CAMP_CMD_KINDS ? names[kind] : "?"; }

void dp_script_load(CampScript *s) {
    memset(s, 0, sizeof *s);
    s->start_ms = dp_trace_ms();
    const char *path = getenv("DEEPEEL_CAMPAIGN_SCRIPT");
    FILE *f = path && *path ? fopen(path, "r") : NULL;
    if (!f) return;
    char line[128];
    while (s->n < sizeof s->cmd / sizeof *s->cmd && fgets(line, sizeof line, f)) {
        CampCommand c = { 0 };
        char word[16];
        int used = 0;
        if (line[0] == '#' || sscanf(line, "%lf %15s %n", &c.at, word, &used) < 2) continue;
        for (c.kind = 0; c.kind < CAMP_CMD_KINDS && strcmp(word, names[c.kind]); c.kind++) {}
        const char *rest = line + used;
        if (((c.kind == CAMP_CMD_RESIZE || c.kind == CAMP_CMD_CLICK) && sscanf(rest, "%d %d", &c.a, &c.b) != 2) ||
            (c.kind == CAMP_CMD_TILE && sscanf(rest, "%d", &c.a) != 1) ||
            (c.kind == CAMP_CMD_KEY && sscanf(rest, "%31s", c.name) != 1) || c.kind == CAMP_CMD_KINDS) {
            fprintf(stderr, "deepeel: ignored campaign script line: %s", line);
            continue;
        }
        s->cmd[s->n++] = c;
    }
    fclose(f);
}
int dp_script_due(const CampScript *s, CampCommand *out) {
    if (s->next >= s->n || dp_trace_ms() - s->start_ms < s->cmd[s->next].at * 1000.0) return 0;
    *out = s->cmd[s->next];
    return 1;
}
void dp_script_done(CampScript *s) { s->next++; }
