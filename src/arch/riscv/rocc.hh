/*
 * RoCC accelerator hook for the RISC-V ISA.
 *
 * custom-3 (opcode 0x7b) instructions with funct3 3 or 7 are RoCC
 * commands; funct3 0 stays gem5's m5ops. A RoCC command is handed, at
 * execute time, to the accelerator registered for the issuing thread's
 * System. A fence waits until that accelerator has drained, like Rocket's
 * fence waiting on rocc.busy.
 *
 * The fence wait suspends the thread from inside execute. That is safe on
 * CPU models that execute non-memory instructions in order at commit
 * (TimingSimple, Minor); O3 support needs its own commit-time hook.
 */

#ifndef __ARCH_RISCV_ROCC_HH__
#define __ARCH_RISCV_ROCC_HH__

#include <cstdint>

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

    /** Accept a committed command and return the value written to rd. */
    virtual uint64_t issue(ThreadContext *tc, uint32_t inst,
                           uint64_t rs1, uint64_t rs2) = 0;

    /** True while any accepted command has not completed. */
    virtual bool busy() const = 0;

    /** Suspend @tc now; activate it again once busy() turns false. */
    virtual void suspendUntilIdle(ThreadContext *tc) = 0;
};

void registerRocc(System *system, RoccAccelerator *accelerator);

uint64_t roccIssue(ThreadContext *tc, uint32_t inst,
                   uint64_t rs1, uint64_t rs2);

void roccFence(ThreadContext *tc);

} // namespace RiscvISA
} // namespace gem5

#endif // __ARCH_RISCV_ROCC_HH__
