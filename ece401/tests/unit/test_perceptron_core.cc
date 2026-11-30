/*
 * Unit tests for src/cpu/pred/perceptron_core.hh (the simulator-independent
 * part of PerceptronBP). Build and run without gem5:
 *
 *   g++ -std=c++17 -O2 -I src ece401/tests/unit/test_perceptron_core.cc \
 *       -o /tmp/test_perceptron_core && /tmp/test_perceptron_core
 *
 * (ece401/scripts/run_tests.sh does this for you.)
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "cpu/pred/perceptron_core.hh"

using gem5::branch_prediction::perceptron::paperThreshold;
using gem5::branch_prediction::perceptron::paperWeightBits;
using gem5::branch_prediction::perceptron::perceptronsForBudget;
using gem5::branch_prediction::perceptron::PerceptronTable;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                      \
    do {                                                                      \
        ++checks;                                                             \
        if (!(cond)) {                                                        \
            ++failures;                                                       \
            std::printf("  FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond);   \
            std::printf(__VA_ARGS__);                                         \
            std::printf("\n");                                                \
        }                                                                     \
    } while (0)

/** Deterministic xorshift64 so the tests are repeatable. */
static uint64_t rngState = 0x9E3779B97F4A7C15ULL;
static uint64_t
rnd()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 7;
    rngState ^= rngState << 17;
    return rngState;
}

/**
 * Train perceptron 0 on random histories labelled by f(history) for
 * `train_steps` steps, then return its accuracy on `test_steps` fresh
 * random histories (no training while testing).
 */
template <typename F>
static double
learnAccuracy(PerceptronTable &t, F f, int train_steps, int test_steps)
{
    for (int i = 0; i < train_steps; i++) {
        uint64_t h = rnd();
        int y = t.output(0, h);
        t.train(0, h, y, f(h));
    }
    int correct = 0;
    for (int i = 0; i < test_steps; i++) {
        uint64_t h = rnd();
        correct += PerceptronTable::predictTaken(t.output(0, h)) == f(h);
    }
    return static_cast<double>(correct) / test_steps;
}

static void
testPaperFormulas()
{
    std::printf("paper formulas (Sec. 5.1, Table 1)\n");
    // theta = floor(1.93 h + 14)
    CHECK(paperThreshold(12) == 37, "got %d", paperThreshold(12));
    CHECK(paperThreshold(28) == 68, "got %d", paperThreshold(28));
    CHECK(paperThreshold(62) == 133, "got %d", paperThreshold(62));
    // The paper reports 7-bit weights at h = 12 and 9-bit at h = 62.
    CHECK(paperWeightBits(37) == 7, "got %u", paperWeightBits(37));
    CHECK(paperWeightBits(68) == 8, "got %u", paperWeightBits(68));
    CHECK(paperWeightBits(133) == 9, "got %u", paperWeightBits(133));
    // 4 KB budget at h = 28: 32768 bits / (29 weights x 8 bits) = 141.
    CHECK(perceptronsForBudget(4096, 28, 8) == 141, "got %u",
          perceptronsForBudget(4096, 28, 8));
    PerceptronTable t(141, 28, 68, 8);
    CHECK(t.storageBits() <= 4096 * 8, "uses %llu bits",
          (unsigned long long)t.storageBits());
    CHECK(t.maxWeight() == 127 && t.minWeight() == -128, "range %d..%d",
          t.minWeight(), t.maxWeight());
}

static void
testOutputAndIndex()
{
    std::printf("output, prediction and indexing\n");
    PerceptronTable t(7, 4, 21, 7);
    CHECK(t.output(3, 0) == 0, "zero weights give y = 0");
    CHECK(PerceptronTable::predictTaken(0), "y = 0 predicts taken");
    CHECK(!PerceptronTable::predictTaken(-1), "y < 0 predicts not taken");
    CHECK(t.index(100) == 100 % 7, "index is pc mod N");

    // One training step on a misprediction: every weight moves by +/-1.
    // history 0b0101: x1 = +1, x2 = -1, x3 = +1, x4 = -1. Not taken: t = -1.
    t.train(2, 0x5, t.output(2, 0x5), false);
    CHECK(t.weight(2, 0) == -1, "bias %d", t.weight(2, 0));
    CHECK(t.weight(2, 1) == -1 && t.weight(2, 2) == 1 &&
              t.weight(2, 3) == -1 && t.weight(2, 4) == 1,
          "weights %d %d %d %d", t.weight(2, 1), t.weight(2, 2),
          t.weight(2, 3), t.weight(2, 4));
    // y = w0 + sum x_i w_i = -1 + (-1 - 1 - 1 - 1) = -5 for that history.
    CHECK(t.output(2, 0x5) == -5, "y = %d", t.output(2, 0x5));
    // Other perceptrons are untouched.
    CHECK(t.output(1, 0x5) == 0, "perceptron 1 changed");
}

static void
testTrainingRule()
{
    std::printf("training rule: train if wrong or |y| <= theta\n");
    PerceptronTable t(1, 2, 3, 8);
    // Correct but |y| = 0 <= theta: trains.
    CHECK(t.train(0, 0x3, 0, true), "should train at y = 0");
    // Correct with |y| > theta: no training, weights unchanged.
    int before = t.weight(0, 0);
    CHECK(!t.train(0, 0x3, 10, true), "should not train when confident");
    CHECK(t.weight(0, 0) == before, "weights changed");
    // Wrong even with large |y|: trains.
    CHECK(t.train(0, 0x3, 10, false), "should train on a misprediction");
}

static void
testLinearSeparability()
{
    std::printf("linearly separable vs. inseparable functions (Sec. 3.4)\n");
    // AND of the two most recent outcomes: linearly separable.
    {
        PerceptronTable t(1, 8, paperThreshold(8), 8);
        double acc = learnAccuracy(
            t, [](uint64_t h) { return (h & 1) && (h & 2); }, 2000, 4000);
        CHECK(acc == 1.0, "AND accuracy %.3f", acc);
    }
    // Majority of 3 outcomes: linearly separable.
    {
        PerceptronTable t(1, 8, paperThreshold(8), 8);
        double acc = learnAccuracy(
            t,
            [](uint64_t h) {
                return ((h & 1) + ((h >> 1) & 1) + ((h >> 2) & 1)) >= 2;
            },
            2000, 4000);
        CHECK(acc == 1.0, "MAJ3 accuracy %.3f", acc);
    }
    // XOR of the two most recent outcomes: not linearly separable, so a
    // perceptron cannot exceed 75% on uniform inputs.
    {
        PerceptronTable t(1, 8, paperThreshold(8), 8);
        double acc = learnAccuracy(
            t, [](uint64_t h) { return ((h ^ (h >> 1)) & 1) != 0; }, 20000,
            4000);
        CHECK(acc < 0.80, "XOR accuracy %.3f should stay low", acc);
    }
}

static void
testLongHistory()
{
    std::printf("long-distance correlation (Sec. 5.2)\n");
    // The outcome equals the branch 40 branches ago.
    auto f = [](uint64_t h) { return ((h >> 39) & 1) != 0; };
    PerceptronTable longer(1, 48, paperThreshold(48), 9);
    double acc_long = learnAccuracy(longer, f, 3000, 4000);
    CHECK(acc_long == 1.0, "h = 48 accuracy %.3f", acc_long);
    // With only 16 bits of history the correlated bit is invisible.
    PerceptronTable shorter(1, 16, paperThreshold(16), 8);
    double acc_short = learnAccuracy(shorter, f, 3000, 4000);
    CHECK(acc_short < 0.6, "h = 16 accuracy %.3f should be ~0.5", acc_short);
}

static void
testSaturation()
{
    std::printf("weights saturate at their width\n");
    PerceptronTable t(1, 4, 1000, 4); // 4-bit weights: -8..7
    uint64_t saturations = 0;
    for (int i = 0; i < 100; i++) {
        t.train(0, 0xF, -1, true, &saturations); // always "wrong"
    }
    bool in_range = true;
    for (unsigned i = 0; i <= 4; i++) {
        in_range &= t.weight(0, i) <= 7 && t.weight(0, i) >= -8;
    }
    CHECK(in_range, "weights left the 4-bit range");
    CHECK(t.weight(0, 1) == 7, "weight 1 = %d", t.weight(0, 1));
    CHECK(saturations > 0, "saturations not counted");
}

int
main()
{
    testPaperFormulas();
    testOutputAndIndex();
    testTrainingRule();
    testLinearSeparability();
    testLongHistory();
    testSaturation();
    std::printf("%d checks, %d failures: %s\n", checks, failures,
                failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
