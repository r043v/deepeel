#include "core/dpmachine.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (0)

static void encode(uint8_t *b, uint32_t w) {
    for (unsigned i = 0; i < 4; ++i) b[i] = (uint8_t)(w >> (8 * i));
}

static DpFlowInfo flow(uint32_t w, uint32_t next) {
    uint8_t bytes[8];
    encode(bytes, w);
    encode(bytes + 4, next);
    DpFlowInfo f;
    dp_isa_arm920t()->flow(bytes, 0x8000, &f);
    return f;
}

int main(void) {
    DpFlowInfo f = flow(0x1afffffc, 0);
    CHECK(f.kind == DP_FLOW_COND && f.cond == 1 && f.fall && f.target == 0x7ff8);
    f = flow(0xeb000001, 0);
    CHECK(f.kind == DP_FLOW_CALL && f.target == 0x800c && f.length == 4);
    f = flow(0xe1a0e00f, 0xe12fff13);
    CHECK(f.kind == DP_FLOW_CALL && f.length == 8 && f.pair == 3);
    f = flow(0xe1a0e00f, 0xe592f000);
    CHECK(f.kind == DP_FLOW_CALL && f.length == 8 && f.pair == DP_REG_PAIR_NONE);
    CHECK(flow(0xe1a0e00f, 0x112fff13).length == 4);
    CHECK(flow(0xe1a0e00f, 0xe12fff1e).length == 4);
    CHECK(flow(0xe12fff1e, 0).kind == DP_FLOW_RET);
    CHECK(flow(0xe25ef004, 0).kind == DP_FLOW_RET);
    CHECK(flow(0xe8bd8000, 0).kind == DP_FLOW_RET);
    CHECK(flow(0xe12fff30, 0).kind == DP_FLOW_ILLEGAL);
    CHECK(flow(0xe79ff110, 0).kind == DP_FLOW_ILLEGAL);
    CHECK(flow(0xe1d12aff, 0).kind == DP_FLOW_SEQ);
    CHECK(flow(0xe0100291, 0).kind == DP_FLOW_SEQ);
    CHECK(flow(0xee110f10, 0).kind == DP_FLOW_SEQ);
    f = flow(0x979ff100, 0);
    CHECK(f.kind == DP_FLOW_INDIRECT && f.fall && f.cond == 9);
    f = flow(0x308ff102, 0);
    CHECK(f.kind == DP_FLOW_INDIRECT && f.fall && f.cond == 3);
    return 0;
}
