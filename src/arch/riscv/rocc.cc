#include "arch/riscv/rocc.hh"

#include <unordered_map>

#include "base/logging.hh"
#include "cpu/thread_context.hh"

namespace gem5
{

namespace RiscvISA
{

namespace
{

std::unordered_map<System *, RoccAccelerator *> &
registry()
{
    static std::unordered_map<System *, RoccAccelerator *> accelerators;
    return accelerators;
}

RoccAccelerator *
find(ThreadContext *tc)
{
    auto &accelerators = registry();
    auto it = accelerators.find(tc->getSystemPtr());
    return it == accelerators.end() ? nullptr : it->second;
}

} // anonymous namespace

void
registerRocc(System *system, RoccAccelerator *accelerator)
{
    panic_if(registry().count(system),
             "Two RoCC accelerators registered on one System");
    registry()[system] = accelerator;
}

uint64_t
roccIssue(ThreadContext *tc, uint32_t inst, uint64_t rs1, uint64_t rs2)
{
    RoccAccelerator *accelerator = find(tc);
    panic_if(!accelerator,
             "RoCC instruction %#x executed with no accelerator", inst);
    return accelerator->issue(tc, inst, rs1, rs2);
}

void
roccFence(ThreadContext *tc)
{
    RoccAccelerator *accelerator = find(tc);
    if (accelerator && accelerator->busy())
        accelerator->suspendUntilIdle(tc);
}

} // namespace RiscvISA
} // namespace gem5
