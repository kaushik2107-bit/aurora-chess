#include "timeman.hpp"

#include <gtest/gtest.h>

namespace
{

    TEST(TimeManagerTests, UsesFixedMoveTimeMinusOverhead)
    {
        // Default move overhead is 20 ms.
        const aurora::chess::TimePlan plan = aurora::chess::plan_time(aurora::chess::TimeControl{.move_time_ms = 250},
                                                                      aurora::chess::Color::White, false);

        EXPECT_TRUE(plan.active);
        EXPECT_EQ(plan.optimum.count(), 230);
        EXPECT_EQ(plan.maximum.count(), 230);
    }

    TEST(TimeManagerTests, FixedMoveTimeNeverDropsBelowOneMillisecond)
    {
        const aurora::chess::TimePlan plan = aurora::chess::plan_time(
            aurora::chess::TimeControl{.move_time_ms = 10, .move_overhead_ms = 50}, aurora::chess::Color::White, false);

        EXPECT_TRUE(plan.active);
        EXPECT_EQ(plan.optimum.count(), 1);
        EXPECT_EQ(plan.maximum.count(), 1);
    }

    TEST(TimeManagerTests, PlansConservativeClockBudget)
    {
        aurora::chess::TimeControl control;
        control.white_time_ms = 30'000;
        control.black_time_ms = 20'000;
        control.white_increment_ms = 500;
        control.black_increment_ms = 0;

        const aurora::chess::TimePlan plan = aurora::chess::plan_time(control, aurora::chess::Color::White, false);

        EXPECT_TRUE(plan.active);
        EXPECT_GT(plan.optimum.count(), 0);
        EXPECT_GE(plan.maximum, plan.optimum);
        EXPECT_LT(plan.maximum.count(), 30'000);
    }

    TEST(TimeManagerTests, UsesMovesToGoForSessionTimeControl)
    {
        aurora::chess::TimeControl control;
        control.black_time_ms = 10'000;
        control.moves_to_go = 10;

        const aurora::chess::TimePlan plan = aurora::chess::plan_time(control, aurora::chess::Color::Black, false);

        EXPECT_TRUE(plan.active);
        EXPECT_NEAR(plan.optimum.count(), 998, 5);
        EXPECT_GE(plan.maximum, plan.optimum);
    }

    TEST(TimeManagerTests, AppliesMoveOverhead)
    {
        aurora::chess::TimeControl low_overhead;
        low_overhead.white_time_ms = 10'000;
        low_overhead.moves_to_go = 10;
        low_overhead.move_overhead_ms = 0;

        aurora::chess::TimeControl high_overhead = low_overhead;
        high_overhead.move_overhead_ms = 1'000;

        const aurora::chess::TimePlan low = aurora::chess::plan_time(low_overhead, aurora::chess::Color::White, false);
        const aurora::chess::TimePlan high =
            aurora::chess::plan_time(high_overhead, aurora::chess::Color::White, false);

        EXPECT_TRUE(low.active);
        EXPECT_TRUE(high.active);
        EXPECT_LT(high.optimum, low.optimum);
        EXPECT_LT(high.maximum, low.maximum);
    }

    TEST(TimeManagerTests, ReturnsInactiveWithoutClock)
    {
        const aurora::chess::TimePlan plan =
            aurora::chess::plan_time(aurora::chess::TimeControl{}, aurora::chess::Color::White, false);

        EXPECT_FALSE(plan.active);
    }

    using std::chrono::milliseconds;

    aurora::chess::TimePlan clock_plan()
    {
        return aurora::chess::TimePlan{true, milliseconds{1000}, milliseconds{5000}, true};
    }

    TEST(IterationTimerTests, ClockPlansAreAdaptiveButFixedMoveTimeIsNot)
    {
        aurora::chess::TimeControl control;
        control.white_time_ms = 30'000;
        control.black_time_ms = 30'000;
        EXPECT_TRUE(aurora::chess::plan_time(control, aurora::chess::Color::White, false).adaptive);
        EXPECT_FALSE(aurora::chess::plan_time(aurora::chess::TimeControl{.move_time_ms = 250},
                                              aurora::chess::Color::White, false)
                         .adaptive);
    }

    TEST(IterationTimerTests, StableBestMoveShrinksTheSoftLimit)
    {
        aurora::chess::IterationTimer timer;
        timer.record(11, 30, milliseconds{1});
        const auto fresh = timer.soft_limit(clock_plan());
        for (int i = 2; i <= 8; ++i)
        {
            timer.record(11, 30, milliseconds{i});
        }
        const auto stable = timer.soft_limit(clock_plan());
        EXPECT_GT(fresh, milliseconds{1000});
        EXPECT_LT(stable, milliseconds{1000});

        timer.record(22, 30, milliseconds{9}); // best move changes again
        EXPECT_EQ(timer.soft_limit(clock_plan()), fresh);
    }

    TEST(IterationTimerTests, ScoreDropExtendsTheSoftLimitUpToTheMaximum)
    {
        aurora::chess::IterationTimer timer;
        for (int i = 1; i <= 3; ++i)
        {
            timer.record(11, 50, milliseconds{i});
        }
        const auto steady = timer.soft_limit(clock_plan());
        timer.record(11, -150, milliseconds{4});
        const auto dropped = timer.soft_limit(clock_plan());
        EXPECT_GT(dropped, steady);
        EXPECT_LE(dropped, clock_plan().maximum);
    }

    TEST(IterationTimerTests, StopsWhenTheNextIterationWouldHitTheHardLimit)
    {
        aurora::chess::IterationTimer timer;
        timer.record(11, 0, milliseconds{100});
        timer.record(22, 0, milliseconds{400}); // last iteration took 300 ms, best move unstable
        const auto plan = aurora::chess::TimePlan{true, milliseconds{1000}, milliseconds{1200}, true};
        EXPECT_FALSE(timer.should_stop(plan, milliseconds{400}));
        // 700 + 2 * 300 >= 1200: the next iteration would be cut off, so do not start it.
        EXPECT_TRUE(timer.should_stop(plan, milliseconds{700}));
    }

    TEST(IterationTimerTests, FixedMoveTimeOnlyStopsAtTheOptimum)
    {
        aurora::chess::IterationTimer timer;
        timer.record(11, 0, milliseconds{100});
        timer.record(11, 0, milliseconds{200});
        const auto plan = aurora::chess::TimePlan{true, milliseconds{230}, milliseconds{230}, false};
        EXPECT_FALSE(timer.should_stop(plan, milliseconds{200}));
        EXPECT_TRUE(timer.should_stop(plan, milliseconds{230}));
    }

} // namespace
