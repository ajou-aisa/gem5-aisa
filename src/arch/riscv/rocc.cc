#include "arch/riscv/rocc.hh"

#include <unordered_map>

#include "base/logging.hh"
#include "cpu/minor/commit_stall.hh"
#include "cpu/thread_context.hh"
#include "sim/faults.hh"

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

/*
 * Leaves rd and the PC alone and parks the thread; it re-executes once
 * woken. A fence parks until the accelerator is idle, a command until its
 * retry can make progress. On O3 this runs in Commit::commitHead, not
 * execute; the subsequent trap squash restarts at the unchanged PC.
 */
class RoccRetry : public FaultBase
{
  public:
    explicit RoccRetry(RoccAccelerator *accelerator)
        : accelerator(accelerator)
    {}

    FaultName name() const override { return "rocc_retry"; }

    void
    invoke(ThreadContext *tc, const StaticInstPtr &inst =
               nullStaticInstPtr) override
    {
        accelerator->parkUntilReady(tc);
    }

  private:
    RoccAccelerator *accelerator;
};

// RocketCore.scala:354-358,905: busy interlocks FENCE; it does not
// redirect fetch. A rejected RoCC command, in contrast, replays in WB.
class RoccFenceRetry : public minor::CommitStall
{
  public:
    explicit RoccFenceRetry(RoccAccelerator *acc) : accelerator(acc) {}
    FaultName name() const override { return "rocc_fence_wait"; }
    void observeWait(ThreadContext *tc) override
    {
        accelerator->observeFenceWait(tc);
    }
    void invoke(ThreadContext *tc, const StaticInstPtr &) override
    {
        accelerator->suspendUntilIdle(tc);
    }
  private:
    RoccAccelerator *accelerator;
};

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

Fault
roccIssue(ThreadContext *tc, uint32_t inst, uint64_t rs1, uint64_t rs2,
          uint64_t &rd)
{
    RoccAccelerator *accelerator = find(tc);
    panic_if(!accelerator,
             "RoCC instruction %#x executed with no accelerator", inst);
    const auto value = accelerator->issue(tc, inst, rs1, rs2);
    if (!value)
        return std::make_shared<RoccRetry>(accelerator);
    rd = *value;
    return NoFault;
}

Fault
roccFence(ThreadContext *tc)
{
    RoccAccelerator *accelerator = find(tc);
    if (accelerator && accelerator->busy())
        return std::make_shared<RoccFenceRetry>(accelerator);
    return NoFault;
}

} // namespace RiscvISA
} // namespace gem5
