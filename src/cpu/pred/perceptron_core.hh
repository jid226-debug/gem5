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
 * Simulator-independent core of the perceptron branch predictor from
 * D. A. Jimenez and C. Lin, "Dynamic Branch Prediction with Perceptrons",
 * HPCA 2001. It holds the table of perceptrons and implements the output
 * (dot product) and the training rule. It deliberately includes no gem5
 * headers so it can be unit tested on its own
 * (ece401/tests/unit/test_perceptron_core.cc).
 */

#ifndef __CPU_PRED_PERCEPTRON_CORE_HH__
#define __CPU_PRED_PERCEPTRON_CORE_HH__

#include <cstdint>
#include <cstdlib>
#include <vector>

namespace gem5
{

namespace branch_prediction
{

namespace perceptron
{

/**
 * Training threshold from Section 5.1 of the paper:
 * theta = floor(1.93 * h + 14). Integer arithmetic avoids any floating
 * point rounding surprises.
 */
inline int
paperThreshold(unsigned history_length)
{
    return static_cast<int>((193u * history_length + 1400u) / 100u);
}

/**
 * Bits per weight, including the sign bit, that are needed to hold any
 * value in [-theta, theta]: one sign bit plus the number of bits of theta.
 * The paper states "one plus floor(log2 theta)", but the widths it reports
 * (7 bits at h = 12, 9 bits at h = 62) are one bit wider and match this
 * function; floor(log2 theta) magnitude bits cannot represent theta itself.
 */
inline unsigned
paperWeightBits(int theta)
{
    unsigned magnitude_bits = 0;
    for (unsigned v = theta > 0 ? static_cast<unsigned>(theta) : 1u; v;
         v >>= 1) {
        magnitude_bits++;
    }
    return magnitude_bits + 1;
}

/**
 * Largest number of perceptrons whose weights fit in a storage budget.
 * Each perceptron has h history weights plus a bias weight.
 */
inline unsigned
perceptronsForBudget(uint64_t budget_bytes, unsigned history_length,
                     unsigned weight_bits)
{
    const uint64_t bits_per_perceptron =
        static_cast<uint64_t>(history_length + 1) * weight_bits;
    return static_cast<unsigned>(budget_bytes * 8 / bits_per_perceptron);
}

class PerceptronTable
{
  public:
    PerceptronTable(unsigned num_perceptrons, unsigned history_length,
                    int threshold, unsigned weight_bits)
        : numPerceptrons(num_perceptrons),
          histLen(history_length),
          theta(threshold),
          wBits(weight_bits),
          wMax((1 << (weight_bits - 1)) - 1),
          wMin(-(1 << (weight_bits - 1))),
          weights(static_cast<size_t>(num_perceptrons) * (history_length + 1),
                  0)
    {}

    unsigned
    size() const
    {
        return numPerceptrons;
    }
    unsigned
    historyLength() const
    {
        return histLen;
    }
    int
    threshold() const
    {
        return theta;
    }
    unsigned
    weightBits() const
    {
        return wBits;
    }
    int
    maxWeight() const
    {
        return wMax;
    }
    int
    minWeight() const
    {
        return wMin;
    }

    /** Weight storage in bits: what the paper counts as the budget. */
    uint64_t
    storageBits() const
    {
        return static_cast<uint64_t>(numPerceptrons) * (histLen + 1) * wBits;
    }

    /** Step 1 of Sec. 3.5: hash the branch address to an index. */
    unsigned
    index(uint64_t pc_bits) const
    {
        return static_cast<unsigned>(pc_bits % numPerceptrons);
    }

    /**
     * y = w0 + sum_{i=1..h} x_i * w_i, where x_i = +1 if the i-th most
     * recent branch was taken and -1 otherwise. Bit 0 of the history is the
     * most recent branch.
     */
    int
    output(unsigned idx, uint64_t history) const
    {
        const int16_t *w = row(idx);
        int y = w[0];
        for (unsigned i = 0; i < histLen; i++) {
            y += ((history >> i) & 1) ? w[i + 1] : -w[i + 1];
        }
        return y;
    }

    /** A non-negative output means "taken" (Sec. 3.2). */
    static bool
    predictTaken(int y)
    {
        return y >= 0;
    }

    /**
     * Training rule of Sec. 3.3: if sign(y) != t or |y| <= theta, then
     * w_i += t * x_i for every weight (x_0 = 1 for the bias). Weights
     * saturate at the limits of their width.
     *
     * @param y The output that was used to make the prediction.
     * @param saturations If not null, incremented once per clipped update.
     * @return True if the weights were updated.
     */
    bool
    train(unsigned idx, uint64_t history, int y, bool taken,
          uint64_t *saturations = nullptr)
    {
        const bool mispredicted = predictTaken(y) != taken;
        if (!mispredicted && std::abs(y) > theta) {
            return false;
        }
        const int t = taken ? 1 : -1;
        int16_t *w = row(idx);
        bump(w[0], t, saturations);
        for (unsigned i = 0; i < histLen; i++) {
            const int x = ((history >> i) & 1) ? 1 : -1;
            bump(w[i + 1], t * x, saturations);
        }
        return true;
    }

    /** Weight i of perceptron idx (i = 0 is the bias weight). */
    int
    weight(unsigned idx, unsigned i) const
    {
        return row(idx)[i];
    }

  private:
    const int16_t *
    row(unsigned idx) const
    {
        return &weights[static_cast<size_t>(idx) * (histLen + 1)];
    }

    int16_t *
    row(unsigned idx)
    {
        return &weights[static_cast<size_t>(idx) * (histLen + 1)];
    }

    void
    bump(int16_t &w, int delta, uint64_t *saturations) const
    {
        int v = w + delta;
        if (v > wMax || v < wMin) {
            v = v > wMax ? wMax : wMin;
            if (saturations) {
                ++*saturations;
            }
        }
        w = static_cast<int16_t>(v);
    }

    unsigned numPerceptrons;
    unsigned histLen;
    int theta;
    unsigned wBits;
    int wMax;
    int wMin;
    /** N rows of (h + 1) weights; column 0 is the bias weight. */
    std::vector<int16_t> weights;
};

} // namespace perceptron

} // namespace branch_prediction

} // namespace gem5

#endif // __CPU_PRED_PERCEPTRON_CORE_HH__
