#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <span>
#include <string_view>

namespace aurora::chess
{

    // Keeps "bench" to a few seconds: OpenBench re-runs it on every client before each workload.
    inline constexpr std::size_t kDefaultBenchDepth = 8;
    inline constexpr std::size_t kBenchHashMb = 16;

    struct BenchResult
    {
        std::uint64_t nodes{0};
        std::uint64_t nps{0};
        std::chrono::milliseconds elapsed{0};
    };

    [[nodiscard]] std::span<const std::string_view> bench_positions() noexcept;

    // Fixed-depth search over bench_positions() on a fresh single-threaded engine with a cleared hash per
    // position, so the node count depends only on the search code. That count is the "Bench:" signature OpenBench
    // checks. The last line printed is "<nodes> nodes <nps> nps", which is the format OpenBench parses.
    BenchResult run_bench(std::ostream& output, std::size_t depth = kDefaultBenchDepth);

} // namespace aurora::chess
