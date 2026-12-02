#pragma once

// Search parameters that SPSA tunes. A normal build makes each one a compile-time constant, so it costs nothing.
// Building with AURORA_TUNE (make TUNE=1, or the CMake option of the same name) turns each one into a variable and
// exposes it as a UCI spin option of the same name, which is how OpenBench's SPSA sets the values it tries.

#include <vector>

namespace aurora::chess::tune
{

#if defined(AURORA_TUNE)

    struct Param
    {
        const char* name;
        int* value;
        int default_value;
        int min;
        int max;
    };

    [[nodiscard]] inline std::vector<Param>& params()
    {
        static std::vector<Param> registry;
        return registry;
    }

    inline int register_param(const char* name, int* value, int default_value, int min, int max)
    {
        params().push_back(Param{name, value, default_value, min, max});
        return default_value;
    }

#define AURORA_TUNABLE(name, value, min, max)                                                                          \
    static_assert((min) <= (value) && (value) <= (max), #name " default is outside its range");                       \
    inline int name = ::aurora::chess::tune::register_param(#name, &name, value, min, max);

#else

#define AURORA_TUNABLE(name, value, min, max)                                                                          \
    static_assert((min) <= (value) && (value) <= (max), #name " default is outside its range");                       \
    inline constexpr int name = value;

#endif

    // Pre-move pruning.
    AURORA_TUNABLE(RfpMargin, 90, 40, 160)
    AURORA_TUNABLE(RfpImproving, 45, 0, 100)
    AURORA_TUNABLE(RazorBase, 250, 100, 500)
    AURORA_TUNABLE(RazorDepth, 100, 30, 200)
    AURORA_TUNABLE(NmpEvalDivisor, 160, 80, 320)
    AURORA_TUNABLE(ProbcutMargin, 190, 100, 320)
    AURORA_TUNABLE(ProbcutImproving, 45, 0, 100)
    AURORA_TUNABLE(SmallProbcutMargin, 400, 200, 800)

    // Late move reductions: base + ln(depth) * ln(move) / divisor, both in hundredths.
    AURORA_TUNABLE(LmrBase, 45, -50, 150)
    AURORA_TUNABLE(LmrDivisor, 215, 150, 320)

    // Move-loop pruning.
    AURORA_TUNABLE(SeeNoisyMargin, 130, 50, 220)
    AURORA_TUNABLE(SeeQuietMargin, 25, 5, 60)
    AURORA_TUNABLE(NoisyFutilityBase, 210, 80, 360)
    AURORA_TUNABLE(NoisyFutilityDepth, 180, 60, 300)
    AURORA_TUNABLE(QuietFutilityBase, 70, 0, 160)
    AURORA_TUNABLE(QuietFutilityDepth, 95, 40, 160)

    // History: bonus = min((quad * d^2 + lin * d) / 16, max), and thresholds on butterfly + continuation history.
    AURORA_TUNABLE(HistoryBonusQuad, 16, 4, 48)
    AURORA_TUNABLE(HistoryBonusLinear, 0, 0, 256)
    AURORA_TUNABLE(HistoryBonusMax, 8192, 1024, 16384)
    AURORA_TUNABLE(GoodHistory, 4000, 1000, 12000)
    AURORA_TUNABLE(WeakHistory, 256, -2000, 2000)
    AURORA_TUNABLE(BadHistoryPrune, -2000, -8000, 0)
    AURORA_TUNABLE(BadHistoryReduce, -3000, -10000, 0)
    AURORA_TUNABLE(BadHistoryMargin, -4000, -12000, 0)

    // Singular extensions: singular beta = tt value - margin * depth / 16.
    AURORA_TUNABLE(SingularMargin, 32, 8, 64)

    AURORA_TUNABLE(AspirationWindow, 25, 10, 60)

#undef AURORA_TUNABLE

} // namespace aurora::chess::tune
