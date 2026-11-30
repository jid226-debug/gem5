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

#include "cpu/pred/perceptron.hh"

#include <cstdlib>

#include "base/logging.hh"
#include "base/trace.hh"
#include "debug/Perceptron.hh"

namespace gem5
{

namespace branch_prediction
{

namespace
{

/** theta: explicit value, or floor(1.93 h + 14) from the paper. */
int
thresholdFor(const PerceptronBPParams &p)
{
    return p.threshold >= 0
               ? p.threshold
               : perceptron::paperThreshold(p.globalHistoryLength);
}

/** Weight width: explicit value, or just enough to hold +/-theta. */
unsigned
weightBitsFor(const PerceptronBPParams &p)
{
    return p.weightBits ? p.weightBits
                        : perceptron::paperWeightBits(thresholdFor(p));
}

/** N: explicit value, or as many perceptrons as fit in the budget. */
unsigned
numPerceptronsFor(const PerceptronBPParams &p)
{
    if (p.numPerceptrons) {
        return p.numPerceptrons;
    }
    return perceptron::perceptronsForBudget(
        p.budgetBytes, p.globalHistoryLength, weightBitsFor(p));
}

uint64_t
maskFor(unsigned history_length)
{
    return history_length >= 64 ? ~0ULL : ((1ULL << history_length) - 1);
}

} // anonymous namespace

PerceptronBP::PerceptronBP(const PerceptronBPParams &params)
    : ConditionalPredictor(params),
      historyLength(params.globalHistoryLength),
      historyMask(maskFor(params.globalHistoryLength)),
      table(numPerceptronsFor(params), params.globalHistoryLength,
            thresholdFor(params), weightBitsFor(params)),
      globalHistory(params.numThreads, 0),
      stats(this)
{
    fatal_if(historyLength < 1 || historyLength > 64,
             "PerceptronBP: globalHistoryLength must be 1-64 (got %u).",
             historyLength);
    fatal_if(table.weightBits() < 2 || table.weightBits() > 16,
             "PerceptronBP: weightBits must be 2-16 (got %u).",
             table.weightBits());
    fatal_if(table.size() == 0,
             "PerceptronBP: a %u-byte budget cannot hold one perceptron "
             "of %u weights x %u bits.",
             params.budgetBytes, historyLength + 1, table.weightBits());

    inform("PerceptronBP: h=%u, theta=%d, %u-bit weights, %u perceptrons, "
           "%llu bits of weights (%.2f KiB).",
           historyLength, table.threshold(), table.weightBits(), table.size(),
           (unsigned long long)table.storageBits(),
           table.storageBits() / 8192.0);
}

PerceptronBP::BPHistory *
PerceptronBP::makeHistory(ThreadID tid, Addr pc, bool uncond)
{
    BPHistory *hist = new BPHistory;
    hist->globalHistory = globalHistory[tid];
    hist->uncond = uncond;
    if (uncond) {
        hist->index = 0;
        hist->output = 0;
        hist->predTaken = true;
    } else {
        hist->index = table.index(pc >> instShiftAmt);
        hist->output = table.output(hist->index, hist->globalHistory);
        hist->predTaken =
            perceptron::PerceptronTable::predictTaken(hist->output);
    }
    return hist;
}

void
PerceptronBP::pushHistory(ThreadID tid, bool taken)
{
    globalHistory[tid] =
        ((globalHistory[tid] << 1) | (taken ? 1 : 0)) & historyMask;
}

Prediction
PerceptronBP::lookup(ThreadID tid, Addr pc, void *&bp_history)
{
    BPHistory *hist = makeHistory(tid, pc, false);
    bp_history = static_cast<void *>(hist);
    ++stats.lookups;

    DPRINTF(Perceptron,
            "[tid:%i] lookup PC %#x: perceptron %u, y=%d, "
            "predict %s\n",
            tid, pc, hist->index, hist->output,
            hist->predTaken ? "taken" : "not taken");

    return predictWithDefaultLatency(hist->predTaken);
}

void
PerceptronBP::updateHistories(ThreadID tid, Addr pc, bool uncond, bool taken,
                              Addr target, const StaticInstPtr &inst,
                              void *&bp_history)
{
    assert(uncond || bp_history);
    if (uncond && !bp_history) {
        bp_history = static_cast<void *>(makeHistory(tid, pc, true));
    }
    // Speculative update with the predicted direction; squash() and
    // update(squashed = true) repair it if the prediction was wrong.
    pushHistory(tid, taken);
}

void
PerceptronBP::squash(ThreadID tid, void *&bp_history)
{
    BPHistory *hist = static_cast<BPHistory *>(bp_history);
    globalHistory[tid] = hist->globalHistory;
    delete hist;
    bp_history = nullptr;
}

void
PerceptronBP::update(ThreadID tid, Addr pc, bool taken, void *&bp_history,
                     bool squashed, const StaticInstPtr &inst, Addr target)
{
    assert(bp_history);
    BPHistory *hist = static_cast<BPHistory *>(bp_history);

    if (squashed) {
        // This branch was mispredicted: put its real outcome into the
        // history. The weights are trained only when it commits.
        globalHistory[tid] =
            ((hist->globalHistory << 1) | (taken ? 1 : 0)) & historyMask;
        return;
    }

    if (!hist->uncond) {
        ++stats.commits;
        if (hist->predTaken != taken) {
            ++stats.mispredicted;
        }
        stats.outputMagnitude += std::abs(hist->output);

        uint64_t saturations = 0;
        const bool trained = table.train(hist->index, hist->globalHistory,
                                         hist->output, taken, &saturations);
        if (trained) {
            ++stats.trainings;
        }
        stats.weightSaturations += saturations;

        DPRINTF(Perceptron,
                "[tid:%i] commit PC %#x: perceptron %u, y=%d, "
                "predicted %s, actual %s, %s\n",
                tid, pc, hist->index, hist->output,
                hist->predTaken ? "T" : "NT", taken ? "T" : "NT",
                trained ? "trained" : "no training");
    }

    delete hist;
    bp_history = nullptr;
}

void
PerceptronBP::branchPlaceholder(ThreadID tid, Addr pc, bool uncond,
                                void *&bp_history)
{
    // Decoupled front-end: a branch the BPU did not see. Record the state
    // so a later squash or commit can repair the history and train.
    bp_history = static_cast<void *>(makeHistory(tid, pc, uncond));
}

PerceptronBP::PerceptronStats::PerceptronStats(statistics::Group *parent)
    : statistics::Group(parent),
      ADD_STAT(lookups, statistics::units::Count::get(),
               "Conditional-branch predictions made (including "
               "wrong-path branches)"),
      ADD_STAT(commits, statistics::units::Count::get(),
               "Committed conditional branches seen by the training logic"),
      ADD_STAT(mispredicted, statistics::units::Count::get(),
               "Committed conditional branches whose direction was "
               "mispredicted"),
      ADD_STAT(trainings, statistics::units::Count::get(),
               "Commits that updated the weights (mispredicted or "
               "|y| <= theta)"),
      ADD_STAT(weightSaturations, statistics::units::Count::get(),
               "Weight updates clipped at the weight width"),
      ADD_STAT(outputMagnitude, statistics::units::Count::get(),
               "Sum of |y| over committed conditional branches"),
      ADD_STAT(trainingRate, statistics::units::Ratio::get(),
               "Fraction of committed conditional branches that trained "
               "the perceptron",
               trainings / commits),
      ADD_STAT(avgOutputMagnitude, statistics::units::Ratio::get(),
               "Average |y| at commit (prediction confidence)",
               outputMagnitude / commits)
{}

} // namespace branch_prediction

} // namespace gem5
