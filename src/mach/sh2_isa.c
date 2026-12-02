#include "../platform/saturn/saturn_platform.h"

static int flow(const uint8_t *b, uint32_t pc, DpFlowInfo *f)
{
    const uint16_t op = (uint16_t)b[0] << 8 | b[1];
    const SaturnInsn i = saturn_decode(op);
    *f = (DpFlowInfo){ .length = 2 + i.delay * 2, .target = -1,
        .cond = -1, .pair = DP_REG_PAIR_NONE };
    switch (i.kind) {
    case SATURN_SEQ: f->kind = DP_FLOW_SEQ; f->fall = 1; break;
    case SATURN_CONDITIONAL:
        f->kind = DP_FLOW_COND;
        f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        f->cond = (op & 0x0200) != 0;
        f->fall = 1;
        f->replay_condition = i.delay;
        break;
    case SATURN_BRANCH:
        f->kind = DP_FLOW_JUMP;
        f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        break;
    case SATURN_CALL:
        f->kind = DP_FLOW_CALL;
        f->fall = f->call = 1;
        if ((op >> 12) == 11) f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        else f->pair = i.reg;
        break;
    case SATURN_INDIRECT: f->kind = DP_FLOW_INDIRECT; f->pair = i.reg; break;
    case SATURN_RETURN: f->kind = DP_FLOW_RET; break;
    case SATURN_TRAP: f->kind = DP_FLOW_CALL; f->fall = f->call = 1; break;
    case SATURN_HALT: f->halt = 1; break;
    case SATURN_INVALID: f->kind = DP_FLOW_ILLEGAL; break;
    }
    if (i.delay && saturn_decode((uint16_t)b[2] << 8 | b[3]).kind != SATURN_SEQ)
        f->kind = DP_FLOW_ILLEGAL;
    return 1;
}

static int length(uint8_t byte)
{
    (void)byte;
    return 2;
}

static uint32_t reg_target(const uint8_t *b, uint32_t pc, uint32_t value)
{
    return (b[0] >> 4) == 0 ? pc + 4 + value : value;
}

const DpIsa *dp_isa_sh2(void)
{
    static const DpIsa isa = {
        .name = "sh2", .ptr_width = 4, .big_endian = 1,
        .length = length, .flow = flow, .reg_target = reg_target,
        .code_min = SATURN_WRAM_L,
    };
    return &isa;
}
