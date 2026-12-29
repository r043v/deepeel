// The deepeel side of isa_decoders.cpp: dpmachine.h is C only.
#include "core/dpmachine.h"

const DpIsa *dp_isa_z80(void);
const DpIsa *dp_isa_m6502(void);
const DpIsa *dp_isa_sm83(void);

// returns the length (0 when rejected); *target is -1 without a direct destination
int isa_shim_flow(int which, const uint8_t *bytes, uint32_t pc, long *target)
{
    DpFlowInfo f;
    const int length = (which == 2 ? dp_isa_sm83() : which ? dp_isa_m6502() : dp_isa_z80())->flow(bytes, pc, &f);
    *target = -1;
    if (length <= 0 || f.kind == DP_FLOW_ILLEGAL) return 0;
    if (f.kind != DP_FLOW_INDIRECT && !f.rst && (f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL))
        *target = f.target;
    return length;
}
