// SPDX-License-Identifier: BSD-3-Clause
#ifndef __CPU_MINOR_COMMIT_STALL_HH__
#define __CPU_MINOR_COMMIT_STALL_HH__

#include "sim/faults.hh"

namespace gem5::minor
{

// Side-effect-free, level-sensitive interlock. Minor can retain the
// instruction at the in-order head; other CPUs use normal fault invocation.
class CommitStall : public FaultBase
{
  public:
    virtual void observeWait(ThreadContext *tc) = 0;
};

} // namespace gem5::minor

#endif
