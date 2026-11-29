#include "engine.hpp"
#include "uci.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <istream>
#include <mutex>
#include <sstream>
#include <streambuf>
#include <string>
#include <thread>

namespace
{

    TEST(UciTests, AcceptsPositionFenCommand)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1\n"
                                 "go perft 1\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("Nodes searched: 48"), std::string::npos);
    }

    TEST(UciTests, AcceptsPositionStartposCommand)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\ngo perft 1\nquit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("Nodes searched: 20"), std::string::npos);
    }

    TEST(UciTests, AppliesPositionMoves)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos moves e2e4 e7e5\ngo perft 1\nquit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("Nodes searched: 29"), std::string::npos);
    }

    TEST(UciTests, ReportsSearchBestMove)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\ngo depth 2\nquit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("info depth 1"), std::string::npos);
        EXPECT_NE(output.str().find("info depth 2"), std::string::npos);
        EXPECT_NE(output.str().find(" hashfull "), std::string::npos);
        EXPECT_NE(output.str().find("seldepth "), std::string::npos);
        EXPECT_NE(output.str().find("bestmove "), std::string::npos);
    }

    TEST(UciTests, ReportsMateScore)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position fen 7k/6pp/8/5K2/8/8/8/1Q6 w - - 0 1\n"
                                 "go depth 1\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("score mate 1"), std::string::npos);
    }

    TEST(UciTests, ReportsUciOptions)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"uci\nquit\n"};
        std::ostringstream output;

        aurora::chess::run_uci_loop(engine, input, output);

        EXPECT_NE(output.str().find("id name Aurora"), std::string::npos);
        EXPECT_NE(output.str().find("option name Hash type spin"), std::string::npos);
        EXPECT_NE(output.str().find("option name Clear Hash type button"), std::string::npos);
        EXPECT_NE(output.str().find("option name Ponder type check"), std::string::npos);
        EXPECT_NE(output.str().find("option name Use NNUE type check"), std::string::npos);
        EXPECT_NE(output.str().find("option name Threads type spin"), std::string::npos);
        EXPECT_NE(output.str().find("Threads=1"), std::string::npos);
        EXPECT_NE(output.str().find("uciok"), std::string::npos);
    }

    TEST(UciTests, AppliesSetOptionCommands)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"setoption name Hash value 32\n"
                                 "setoption name Threads value 2\n"
                                 "setoption name Clear Hash\n"
                                 "isready\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("readyok"), std::string::npos);
    }

    TEST(UciTests, StopReturnsBestMoveFromBackgroundSearch)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\n"
                                 "setoption name Threads value 2\n"
                                 "go depth 8\n"
                                 "stop\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("bestmove "), std::string::npos);
        EXPECT_EQ(output.str().find("bestmove 0000"), std::string::npos);
    }

    TEST(UciTests, PonderWaitsForPonderhitBeforeBestMove)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"setoption name Ponder value true\n"
                                 "position startpos\n"
                                 "go ponder depth 1\n"
                                 "isready\n"
                                 "ponderhit\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));

        const std::string text = output.str();
        const auto ready = text.find("readyok");
        const auto best = text.find("bestmove ");
        ASSERT_NE(ready, std::string::npos);
        ASSERT_NE(best, std::string::npos);
        EXPECT_LT(ready, best);
    }

    TEST(UciTests, PrintsPonderMoveWhenPonderIsEnabled)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"setoption name Ponder value true\n"
                                 "position startpos\n"
                                 "go depth 3\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));

        const std::string text = output.str();
        EXPECT_NE(text.find("bestmove "), std::string::npos);
        EXPECT_NE(text.find(" ponder "), std::string::npos);
    }

    TEST(UciTests, PrintsOneInfoLinePerDepthWithThreads)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\n"
                                 "setoption name Threads value 4\n"
                                 "go depth 4\n"
                                 "quit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));

        const std::string text = output.str();
        EXPECT_EQ(std::count(text.begin(), text.end(), '\n'), 5);
        EXPECT_NE(text.find("info depth 4"), std::string::npos);
        EXPECT_NE(text.find("bestmove "), std::string::npos);
    }

    TEST(UciTests, NewGameResetsPosition)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos moves e2e4\nucinewgame\ngo perft 1\nquit\n"};
        std::ostringstream output;

        aurora::chess::run_uci_loop(engine, input, output);

        EXPECT_NE(output.str().find("Nodes searched: 20"), std::string::npos);
    }

    TEST(UciTests, AcceptsTimeStyleGoCommand)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\ngo movetime 1\nquit\n"};
        std::ostringstream output;

        EXPECT_NO_THROW(aurora::chess::run_uci_loop(engine, input, output));
        EXPECT_NE(output.str().find("bestmove "), std::string::npos);
    }

    TEST(UciTests, PrintsBoardAndEvaluation)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\nd\neval\nquit\n"};
        std::ostringstream output;

        aurora::chess::run_uci_loop(engine, input, output);

        EXPECT_NE(output.str().find("Fen:"), std::string::npos);
        EXPECT_NE(output.str().find("info string eval "), std::string::npos);
    }

    // Input buffer that blocks until the test supplies more text, like a GUI pipe that is still open.
    class BlockingInputBuffer final : public std::streambuf
    {
    public:
        void push(std::string text)
        {
            {
                std::lock_guard lock{mutex_};
                pending_ += text;
            }
            cv_.notify_all();
        }

    protected:
        int_type underflow() override
        {
            std::unique_lock lock{mutex_};
            cv_.wait(lock, [&] { return !pending_.empty(); });
            current_.swap(pending_);
            pending_.clear();
            setg(current_.data(), current_.data(), current_.data() + current_.size());
            return traits_type::to_int_type(current_.front());
        }

    private:
        std::mutex mutex_;
        std::condition_variable cv_;
        std::string pending_;
        std::string current_;
    };

    TEST(UciTests, InfiniteSearchWaitsForStopBeforeBestMove)
    {
        aurora::chess::Engine engine{"Aurora"};
        BlockingInputBuffer buffer;
        std::istream input{&buffer};
        std::ostringstream output;

        // A checkmated root makes every iteration instant, so the depth cap is reached long before "stop".
        buffer.push("position fen 7k/6Q1/6K1/8/8/8/8/8 b - - 0 1\ngo infinite\n");
        std::thread loop{[&] { aurora::chess::run_uci_loop(engine, input, output); }};
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        buffer.push("isready\nstop\nquit\n");
        loop.join();

        const std::string text = output.str();
        const auto ready = text.find("readyok");
        const auto best = text.find("bestmove ");
        ASSERT_NE(ready, std::string::npos);
        ASSERT_NE(best, std::string::npos);
        EXPECT_LT(ready, best);
    }

    TEST(UciTests, BareGoSearchesUntilStop)
    {
        aurora::chess::Engine engine{"Aurora"};
        BlockingInputBuffer buffer;
        std::istream input{&buffer};
        std::ostringstream output;

        // Checkmated root: every iteration is instant, so only "stop" can end a bare "go".
        buffer.push("position fen 7k/6Q1/6K1/8/8/8/8/8 b - - 0 1\ngo\n");
        std::thread loop{[&] { aurora::chess::run_uci_loop(engine, input, output); }};
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        buffer.push("isready\nstop\nquit\n");
        loop.join();

        const std::string text = output.str();
        const auto ready = text.find("readyok");
        const auto best = text.find("bestmove ");
        ASSERT_NE(ready, std::string::npos);
        ASSERT_NE(best, std::string::npos);
        EXPECT_LT(ready, best);
    }

    TEST(UciTests, GoNodesLimitsTheSearch)
    {
        aurora::chess::Engine engine{"Aurora"};
        std::istringstream input{"position startpos\ngo nodes 20000\nquit\n"};
        std::ostringstream output;

        aurora::chess::run_uci_loop(engine, input, output);

        const std::string text = output.str();
        ASSERT_NE(text.find("bestmove "), std::string::npos);
        EXPECT_EQ(text.find("bestmove 0000"), std::string::npos);
        // Every completed iteration reports at most the budget.
        std::istringstream lines{text};
        std::string line;
        std::size_t info_lines = 0;
        while (std::getline(lines, line))
        {
            const auto at = line.find(" nodes ");
            if (line.rfind("info depth", 0) != 0 || at == std::string::npos)
            {
                continue;
            }
            ++info_lines;
            EXPECT_LE(std::stoull(line.substr(at + 7)), 20'000u) << line;
        }
        EXPECT_GT(info_lines, 0u);
    }

    TEST(UciTests, EndOfInputFinishesFixedDepthSearch)
    {
        aurora::chess::Engine engine{"Aurora"};
        // No "quit": input simply ends, as with `echo "go depth 3" | aurora`.
        std::istringstream input{"position startpos\ngo depth 3\n"};
        std::ostringstream output;

        aurora::chess::run_uci_loop(engine, input, output);

        EXPECT_NE(output.str().find("info depth 3"), std::string::npos);
        EXPECT_NE(output.str().find("bestmove "), std::string::npos);
    }

    TEST(UciTests, QuitStopsTimedSearchPromptly)
    {
        aurora::chess::Engine engine{"Aurora"};
        // 60s on the clock gives a ~2s soft limit, which quit must not wait for.
        std::istringstream input{"position startpos\ngo wtime 60000 btime 60000\nquit\n"};
        std::ostringstream output;

        const auto start = std::chrono::steady_clock::now();
        aurora::chess::run_uci_loop(engine, input, output);
        const auto elapsed = std::chrono::steady_clock::now() - start;

        EXPECT_LT(elapsed, std::chrono::milliseconds{1000});
        EXPECT_NE(output.str().find("bestmove "), std::string::npos);
    }

} // namespace
