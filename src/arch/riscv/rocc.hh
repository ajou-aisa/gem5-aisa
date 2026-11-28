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

/*
 * RoCC accelerator hook for the RISC-V ISA.
 *
 * custom-3 (opcode 0x7b) instructions with funct3 3 or 7 are RoCC
 * commands; funct3 0 stays gem5's m5ops. A RoCC command is handed, at
 * execute time, to the accelerator registered for the issuing thread's
 * System. A fence waits until that accelerator has drained, like Rocket's
 * fence waiting on rocc.busy. Minor holds a busy fence at the in-order
 * head; other CPUs park and re-check after wakeup, including FS interrupts.
 *
 * When the accelerator cannot take the command yet (its queue is full),
 * or the command returns a value in rd that is not ready, the instruction
 * faults with RoccRetry: rd and the PC stay unchanged, the thread is
 * parked, and once woken it executes the same instruction again. This is
 * how the core stalls on RoCC backpressure.
 *
 * The decoder marks commands IsNonSpeculative, not IsSerializeAfter. O3
 * holds them in its non-speculative IQ until Commit::commitHead sees them
 * at the ROB head with older stores drained; execute is therefore safe
 * for accelerator side effects without another commit-time issue hook.
 * Fences use the same ROB-head scheduling through their barrier flags.
 *
 * Only fault invocation may park the thread. O3 invokes faults at commit
 * and then schedules a trap squash. Leaving the PC unchanged replays the
 * instruction after wakeup, even if the hart slept through that event.
 * An accepted command waiting for rd must retain its response across this
 * replay rather than issue again. TimingSimple and Minor use the same
 * fault/park/replay protocol.
 */

#ifndef __ARCH_RISCV_ROCC_HH__
#define __ARCH_RISCV_ROCC_HH__

#include <cstdint>
#include <optional>

#include "base/types.hh"

namespace gem5
{

class System;
class ThreadContext;

namespace RiscvISA
{

class RoccAccelerator
{
  public:
    virtual ~RoccAccelerator() = default;

    /**
     * Offer a committed command. Return the value for rd, or nullopt when
     * the command must be retried (not accepted yet, or rd not ready).
     */
    virtual std::optional<uint64_t> issue(ThreadContext *tc, uint32_t inst,
                                          uint64_t rs1, uint64_t rs2) = 0;

    /** Park @tc until a retry of its last issue() can make progress. */
    virtual void parkUntilReady(ThreadContext *tc) = 0;

    /** True while any accepted command has not completed. */
    virtual bool busy() const = 0;
    virtual void
    observeFenceWait(ThreadContext *)
    {}

    /** Suspend @tc now; activate it again once busy() turns false. */
    virtual void suspendUntilIdle(ThreadContext *tc) = 0;

    /**
     * True if @tc's core has its RoCC port wired to this accelerator. Other
     * cores behave like a Rocket tile without RoCC: custom instructions are
     * illegal and FENCE does not wait for the accelerator.
     */
    virtual bool attachedTo(ThreadContext *tc) const = 0;
};

void registerRocc(System *system, RoccAccelerator *accelerator);

/** Execute a RoCC instruction; NoFault means @rd holds the result. */
Fault roccIssue(ThreadContext *tc, uint32_t inst, uint64_t rs1, uint64_t rs2,
                uint64_t &rd);

/** NoFault once the accelerator is idle (or absent). */
Fault roccFence(ThreadContext *tc);

} // namespace RiscvISA
} // namespace gem5

#endif // __ARCH_RISCV_ROCC_HH__
