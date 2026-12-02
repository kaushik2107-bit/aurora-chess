#pragma once

#include <chrono>
#include <optional>

#include "board.hpp"
#include "evaluation.hpp"

namespace aurora::chess
{

    struct TimeControl
    {
        std::optional<int> white_time_ms;
        std::optional<int> black_time_ms;
        std::optional<int> white_increment_ms;
        std::optional<int> black_increment_ms;
        std::optional<int> moves_to_go;
        std::optional<int> move_time_ms;
        int move_overhead_ms{20};
    };

    struct TimePlan
    {
        bool active{false};
        std::chrono::milliseconds optimum{0};
        std::chrono::milliseconds maximum{0};
        // Clock-based plans adapt the soft limit to the search; a fixed movetime does not.
        bool adaptive{false};
    };

    [[nodiscard]] TimePlan plan_time(const TimeControl& control, Color side_to_move, bool ponder) noexcept;

    // Decides, after each completed iteration, whether to start another one.
    class IterationTimer
    {
    public:
        // Call once per completed iteration; search_elapsed is the time since the search started.
        void record(Move best_move, Score score, std::chrono::milliseconds search_elapsed) noexcept;
        // clock_elapsed is the time charged to our clock so far (it restarts on ponderhit).
        [[nodiscard]] bool should_stop(const TimePlan& plan, std::chrono::milliseconds clock_elapsed) const noexcept;
        // The soft limit after scaling the optimum by best-move stability and score drop.
        [[nodiscard]] std::chrono::milliseconds soft_limit(const TimePlan& plan) const noexcept;

    private:
        Move best_move_{0};
        int stability_{0};
        Score score_{0};
        Score score_drop_{0};
        bool has_score_{false};
        std::chrono::milliseconds last_elapsed_{0};
        std::chrono::milliseconds last_iteration_{0};
    };

} // namespace aurora::chess
