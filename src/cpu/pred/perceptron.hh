/*
 * Copyright (c) 2026 ECE 401 (Lehigh University) project group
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

/**
 * @file
 * Global-history perceptron conditional branch predictor
 * (Jimenez and Lin, HPCA 2001), as a gem5 ConditionalPredictor.
 *
 * Prediction: hash the PC to one of N perceptrons and compute
 * y = w0 + sum x_i w_i over the h most recent branch outcomes
 * (x_i = +1 taken, -1 not taken); predict taken iff y >= 0.
 * Training at commit: if the prediction was wrong or |y| <= theta,
 * w_i += t * x_i. The global history is updated speculatively at
 * prediction time and repaired on squashes, like gem5's BiModeBP.
 */

#ifndef __CPU_PRED_PERCEPTRON_HH__
#define __CPU_PRED_PERCEPTRON_HH__

#include <cstdint>
#include <vector>

#include "base/statistics.hh"
#include "cpu/pred/branch_type.hh"
#include "cpu/pred/conditional.hh"
#include "cpu/pred/perceptron_core.hh"
#include "params/PerceptronBP.hh"

namespace gem5
{

namespace branch_prediction
{

class PerceptronBP : public ConditionalPredictor
{
  public:
    PerceptronBP(const PerceptronBPParams &params);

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
    /** State kept from prediction until the branch commits or squashes. */
    struct BPHistory
    {
        /** Global history before this branch (for repair and training). */
        uint64_t globalHistory;
        /** Perceptron used for the prediction. */
        unsigned index;
        /** Output y at prediction time (used by the training rule). */
        int output;
        /** True for unconditional branches: no perceptron is trained. */
        bool uncond;
        /** Predicted direction. */
        bool predTaken;
    };

    /** Snapshot the history and, for conditional branches, predict. */
    BPHistory *makeHistory(ThreadID tid, Addr pc, bool uncond);

    /** Shift one outcome into a thread's global history register. */
    void pushHistory(ThreadID tid, bool taken);

    /** Global history length h (1-64). */
    const unsigned historyLength;
    /** Mask with the low h bits set. */
    const uint64_t historyMask;
    /** The table of perceptrons and the training rule. */
    perceptron::PerceptronTable table;
    /** Speculative global history, one register per thread. */
    std::vector<uint64_t> globalHistory;

    struct PerceptronStats : public statistics::Group
    {
        PerceptronStats(statistics::Group *parent);

        /** Conditional-branch predictions made (incl. wrong-path ones). */
        statistics::Scalar lookups;
        /** Committed conditional branches seen by the training logic. */
        statistics::Scalar commits;
        /** Commits whose prediction was wrong. */
        statistics::Scalar mispredicted;
        /** Commits that updated the weights (wrong or |y| <= theta). */
        statistics::Scalar trainings;
        /** Weight updates clipped at the weight width. */
        statistics::Scalar weightSaturations;
        /** Sum of |y| over commits, for the average confidence. */
        statistics::Scalar outputMagnitude;
        statistics::Formula trainingRate;
        statistics::Formula avgOutputMagnitude;
    } stats;
};

} // namespace branch_prediction

} // namespace gem5

#endif // __CPU_PRED_PERCEPTRON_HH__
