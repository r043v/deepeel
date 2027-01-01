// static_walk.c: see static_walk.h.
#include "static_walk.h"

// Every instruction is visited once and pushes at most two addresses, so the work list needs no cap.
void dp_static_walk(const DpIsa *isa, const uint8_t *img, size_t n, const uint16_t *roots, unsigned nroots,
                    void (*emit)(void *u, uint32_t pc, const uint8_t *b, unsigned len), void *u) {
    if (!img || !n || n > 0x10000) return;
    uint8_t *seen = calloc(n, 1);
    uint32_t *stack = malloc((2 * n + nroots) * sizeof *stack);
    size_t sp = 0;
    if (seen && stack) for (unsigned i = 0; i < nroots; i++) stack[sp++] = roots[i];
    while (sp) {
        const uint32_t pc = stack[--sp];
        if (pc >= n || seen[pc]) continue;
        seen[pc] = 1;
        uint8_t b[10];
        for (unsigned k = 0; k < sizeof b; k++) b[k] = pc + k < n ? img[pc + k] : 0xff;
        unsigned pad = 1;
        for (unsigned k = 0; k < 8 && pad; k++) pad = b[k] == 0x00 || b[k] == 0xff;
        if (pad) continue;
        DpFlowInfo f;
        memset(&f, 0, sizeof f);
        if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL || pc + f.length > n) continue;
        emit(u, pc, b, f.length);
        if ((f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL) &&
            f.target >= 0 && (size_t)f.target < n)
            stack[sp++] = (uint32_t)f.target;
        if (f.kind == DP_FLOW_SEQ || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL) stack[sp++] = pc + f.length;
    }
    free(stack);
    free(seen);
}
