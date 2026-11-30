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

/* ECE 401 (2026): ported to the ConditionalPredictor interface; see
 * gshare.hh.
 */

#include "cpu/pred/gshare.hh"

#include "base/bitfield.hh"
#include "base/intmath.hh"
#include "base/logging.hh"

namespace gem5
{

namespace branch_prediction
{

GshareBP::GshareBP(const GshareBPParams &params)
    : ConditionalPredictor(params),
      globalHistoryReg(params.numThreads, 0),
      globalHistoryBits(params.global_history_bits
                            ? params.global_history_bits
                            : ceilLog2(params.global_predictor_size)),
      globalPredictorSize(params.global_predictor_size),
      globalCtrBits(params.global_counter_bits),
      globalCtrs(globalPredictorSize, SatCounter8(globalCtrBits))
{
    if (!isPowerOf2(globalPredictorSize)) {
        fatal("Invalid global history predictor size.\n");
    }
    fatal_if(globalHistoryBits >
                 static_cast<unsigned>(ceilLog2(globalPredictorSize)),
             "GshareBP: %u history bits do not fit a %u-entry table.",
             globalHistoryBits, globalPredictorSize);

    historyRegisterMask = mask(globalHistoryBits);
    globalHistoryMask = globalPredictorSize - 1;
    takenThreshold = (1ULL << (globalCtrBits - 1)) - 1;

    inform("GshareBP: %u counters x %u bits, %u history bits (%.2f KiB).",
           globalPredictorSize, globalCtrBits, globalHistoryBits,
           globalPredictorSize * globalCtrBits / 8192.0);
}

GshareBP::BPHistory *
GshareBP::makeHistory(ThreadID tid, Addr pc, bool uncond)
{
    BPHistory *history = new BPHistory;
    history->globalHistoryReg = globalHistoryReg[tid];
    history->uncond = uncond;
    history->index =
        (((pc >> instShiftAmt) ^ globalHistoryReg[tid]) & globalHistoryMask);
    assert(history->index < globalPredictorSize);
    history->finalPred = uncond || globalCtrs[history->index] > takenThreshold;
    return history;
}

void
GshareBP::updateHistories(ThreadID tid, Addr pc, bool uncond, bool taken,
                          Addr target, const StaticInstPtr &inst,
                          void *&bp_history)
{
    assert(uncond || bp_history);
    if (uncond && !bp_history) {
        bp_history = static_cast<void *>(makeHistory(tid, pc, true));
    }
    updateGlobalHistReg(tid, taken);
}

void
GshareBP::squash(ThreadID tid, void *&bp_history)
{
    BPHistory *history = static_cast<BPHistory *>(bp_history);
    globalHistoryReg[tid] = history->globalHistoryReg;
    delete history;
    bp_history = nullptr;
}

Prediction
GshareBP::lookup(ThreadID tid, Addr pc, void *&bp_history)
{
    BPHistory *history = makeHistory(tid, pc, false);
    bp_history = static_cast<void *>(history);
    return predictWithDefaultLatency(history->finalPred);
}

void
GshareBP::update(ThreadID tid, Addr pc, bool taken, void *&bp_history,
                 bool squashed, const StaticInstPtr &inst, Addr target)
{
    assert(bp_history);
    BPHistory *history = static_cast<BPHistory *>(bp_history);

    // We do not update the counters speculatively on a squash.
    // We just restore the global history register.
    if (squashed) {
        globalHistoryReg[tid] =
            ((history->globalHistoryReg << 1) | (taken ? 1 : 0)) &
            historyRegisterMask;
        return;
    }

    if (!history->uncond) {
        if (taken) {
            globalCtrs[history->index]++;
        } else {
            globalCtrs[history->index]--;
        }
    }

    delete history;
    bp_history = nullptr;
}

void
GshareBP::branchPlaceholder(ThreadID tid, Addr pc, bool uncond,
                            void *&bp_history)
{
    bp_history = static_cast<void *>(makeHistory(tid, pc, uncond));
}

void
GshareBP::updateGlobalHistReg(ThreadID tid, bool taken)
{
    globalHistoryReg[tid] =
        ((globalHistoryReg[tid] << 1) | (taken ? 1 : 0)) & historyRegisterMask;
}

} // namespace branch_prediction

} // namespace gem5
