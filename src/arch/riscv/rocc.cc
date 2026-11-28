/*
 * Copyright (c) 2026 Ajou University AISA Lab
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met: redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer;
 * redistributions in binary form must reproduce the above copyright
 * notice, this list of conditions and the following disclaimer in the
 * documentation and/or other materials provided with the distribution;
 * neither the name of the copyright holders nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "arch/riscv/rocc.hh"

#include <unordered_map>

#include "arch/riscv/faults.hh"
#include "base/logging.hh"
#include "cpu/commit_stall.hh"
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
    explicit RoccRetry(RoccAccelerator *accelerator) : accelerator(accelerator)
    {}

    FaultName
    name() const override
    {
        return "rocc_retry";
    }

    void
    invoke(ThreadContext *tc,
           const StaticInstPtr &inst = nullStaticInstPtr) override
    {
        accelerator->parkUntilReady(tc);
    }

  private:
    RoccAccelerator *accelerator;
};

// RocketCore.scala:354-358,905: busy interlocks FENCE; it does not
// redirect fetch. A rejected RoCC command, in contrast, replays in WB.
class RoccFenceRetry : public CommitStall
{
  public:
    explicit RoccFenceRetry(RoccAccelerator *acc) : accelerator(acc) {}
    FaultName
    name() const override
    {
        return "rocc_fence_wait";
    }
    void
    observeWait(ThreadContext *tc) override
    {
        accelerator->observeFenceWait(tc);
    }
    void
    invoke(ThreadContext *tc, const StaticInstPtr &) override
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
    panic_if(!accelerator, "RoCC instruction %#x executed with no accelerator",
             inst);
    if (!accelerator->attachedTo(tc)) {
        return std::make_shared<IllegalInstFault>(
            "RoCC instruction on a core without an accelerator", inst);
    }
    const auto value = accelerator->issue(tc, inst, rs1, rs2);
    if (!value) {
        return std::make_shared<RoccRetry>(accelerator);
    }
    rd = *value;
    return NoFault;
}

Fault
roccFence(ThreadContext *tc)
{
    RoccAccelerator *accelerator = find(tc);
    if (accelerator && accelerator->attachedTo(tc) && accelerator->busy()) {
        return std::make_shared<RoccFenceRetry>(accelerator);
    }
    return NoFault;
}

} // namespace RiscvISA
} // namespace gem5
