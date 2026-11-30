/*
 * Copyright (c) 2024-2025 REDS-HEIG-VD and ESL-EPFL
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
 *
 */

/* @file
 * Implementation of a gshare branch predictor
 * (S. McFarling, "Combining Branch Predictors", DEC WRL TN-36, 1993).
 *
 * ECE 401 (2026): ported from the old BPredUnit-subclass form, which the
 * BPredUnit of gem5 26.0 never calls, to the ConditionalPredictor
 * interface, and added global_history_bits so the history length can be
 * shorter than the index (the paper tunes it per budget).
 */

#ifndef __CPU_PRED_GSHARE_PRED_HH__
#define __CPU_PRED_GSHARE_PRED_HH__

#include <cstdint>
#include <vector>

#include "base/sat_counter.hh"
#include "cpu/pred/branch_type.hh"
#include "cpu/pred/conditional.hh"
#include "params/GshareBP.hh"

namespace gem5
{

namespace branch_prediction
{

/**
 * Gshare: a table of saturating counters indexed by the branch address
 * XORed with the global history. The global history is updated
 * speculatively and repaired on squashes.
 */
class GshareBP : public ConditionalPredictor
{
  public:
    GshareBP(const GshareBPParams &params);

    Prediction lookup(ThreadID tid, Addr pc, void *&bp_history) override;

    void updateHistories(ThreadID tid, Addr pc, bool uncond, bool taken,
                         Addr target, const StaticInstPtr &inst,
                         void *&bp_history) override;

    void squash(ThreadID tid, void *&bp_history) override;

    void update(ThreadID tid, Addr pc, bool taken, void *&bp_history,
                bool squashed, const StaticInstPtr &inst,
                Addr target) override;

    void branchPlaceholder(ThreadID tid, Addr pc, bool uncond,
                           void *&bp_history) override;

  private:
    struct BPHistory
    {
        /** Global history before this branch. */
        uint64_t globalHistoryReg;
        /** Counter index used for the prediction. */
        unsigned index;
        bool uncond;
        bool finalPred;
    };

    BPHistory *makeHistory(ThreadID tid, Addr pc, bool uncond);
    void updateGlobalHistReg(ThreadID tid, bool taken);

    /** Speculative global history, one register per thread. */
    std::vector<uint64_t> globalHistoryReg;
    /** Number of history bits XORed into the index. */
    unsigned globalHistoryBits;
    uint64_t historyRegisterMask;
    unsigned globalPredictorSize;
    unsigned globalCtrBits;
    /** Mask for indexing into the counter table. */
    unsigned globalHistoryMask;
    std::vector<SatCounter8> globalCtrs;
    /** Counter value above which a branch is predicted taken. */
    unsigned takenThreshold;
};

} // namespace branch_prediction

} // namespace gem5

#endif // __CPU_PRED_GSHARE_PRED_HH__
