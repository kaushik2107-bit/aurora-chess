#include "timeman.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

namespace aurora::chess
{
    namespace
    {

        constexpr int kDefaultMovesToGo = 30;

        [[nodiscard]] int clamp_positive(int value) noexcept
        {
            return std::max(1, value);
        }

        [[nodiscard]] std::optional<int> time_for_side(const TimeControl& control, Color side_to_move) noexcept
        {
            return side_to_move == Color::White ? control.white_time_ms : control.black_time_ms;
        }

        [[nodiscard]] int increment_for_side(const TimeControl& control, Color side_to_move) noexcept
        {
            const auto increment =
                side_to_move == Color::White ? control.white_increment_ms : control.black_increment_ms;
            return std::max(0, increment.value_or(0));
        }

    } // namespace

    TimePlan plan_time(const TimeControl& control, Color side_to_move, bool ponder) noexcept
    {
        const int move_overhead = std::clamp(control.move_overhead_ms, 0, 5'000);

        if (control.move_time_ms)
        {
            // Leave the overhead for GUI/OS latency, as the clock-based budget does.
            const auto fixed = std::chrono::milliseconds{clamp_positive(*control.move_time_ms - move_overhead)};
            return TimePlan{true, fixed, fixed};
        }

        const auto remaining_time = time_for_side(control, side_to_move);
        if (!remaining_time || *remaining_time <= 0)
        {
            return {};
        }

        const int available = clamp_positive(*remaining_time - move_overhead);
        const int increment = increment_for_side(control, side_to_move);
        const int moves_to_go = control.moves_to_go ? std::clamp(*control.moves_to_go, 1, 50) : kDefaultMovesToGo;

        int optimum = available / moves_to_go + (3 * increment) / 4;
        int maximum = 0;
        if (control.moves_to_go)
        {
            maximum = std::min((available * 8) / 10, std::max(optimum * 3, optimum + increment));
        }
        else
        {
            maximum = std::min((available * 8) / 10, std::max(optimum * 5, optimum + 2 * increment));
        }

        optimum = std::clamp(optimum, 1, available);
        maximum = std::clamp(std::max(maximum, optimum), optimum, available);

        if (ponder)
        {
            optimum = std::min(maximum, optimum + optimum / 4);
        }

        return TimePlan{true, std::chrono::milliseconds{optimum}, std::chrono::milliseconds{maximum}, true};
    }

    void IterationTimer::record(Move best_move, Score score, std::chrono::milliseconds search_elapsed) noexcept
    {
        stability_ = best_move == best_move_ ? std::min(stability_ + 1, 100) : 0;
        best_move_ = best_move;
        score_drop_ = has_score_ ? std::max(0, score_ - score) : 0;
        score_ = score;
        has_score_ = true;
        last_iteration_ = search_elapsed - last_elapsed_;
        last_elapsed_ = search_elapsed;
    }

    std::chrono::milliseconds IterationTimer::soft_limit(const TimePlan& plan) const noexcept
    {
        if (!plan.adaptive)
        {
            return plan.optimum;
        }
        // Spend more while the best move keeps changing, less once it has held for several iterations.
        constexpr std::array<double, 6> kStability{1.30, 1.15, 1.00, 0.90, 0.82, 0.75};
        const double stability = kStability[static_cast<std::size_t>(std::min(stability_, 5))];
        // And more when the score just dropped: up to 1.5x for a fall of 120 cp or more.
        const double drop = 1.0 + std::min(score_drop_, 120) / 240.0;
        const auto scaled = std::chrono::milliseconds{
            static_cast<std::int64_t>(static_cast<double>(plan.optimum.count()) * stability * drop)};
        return std::min(scaled, plan.maximum);
    }

    bool IterationTimer::should_stop(const TimePlan& plan, std::chrono::milliseconds clock_elapsed) const noexcept
    {
        if (!plan.active)
        {
            return false;
        }
        if (clock_elapsed >= soft_limit(plan))
        {
            return true;
        }
        // The next iteration typically takes about twice as long as the last one. If that would run into the
        // hard limit it gets cut off and its result thrown away, so stop now instead.
        return plan.adaptive && clock_elapsed + 2 * last_iteration_ >= plan.maximum;
    }

} // namespace aurora::chess
