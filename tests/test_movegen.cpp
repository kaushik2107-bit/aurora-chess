#include "bench.hpp"
#include "board.hpp"
#include "engine.hpp"
#include "movegen.hpp"
#include "movepick.hpp"

#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

namespace
{

    TEST(MoveGenTests, GeneratesTheInitialPositionMoves)
    {
        aurora::chess::Engine engine{"Aurora"};
        engine.set_position("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

        const auto moves = engine.legal_moves();
        EXPECT_GT(moves.size(), 0u);
    }

    // generate_noisy must list exactly the noisy moves of generate(), in the same order: the move picker
    // relies on this to give the same move order with either generator.
    TEST(MoveGenTests, NoisyGenerationIsTheNoisySubsequenceOfFullGeneration)
    {
        using namespace aurora::chess;
        std::vector<std::string_view> fens{bench_positions().begin(), bench_positions().end()};
        fens.push_back("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");
        fens.push_back("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
        fens.push_back("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8");
        fens.push_back("4k3/1P6/8/3pP3/8/8/6p1/4K2R w K d6 0 1");

        std::uint64_t seed = 0x9E3779B97F4A7C15ull;
        std::size_t positions = 0;
        for (const auto fen : fens)
        {
            Board board{fen};
            // Walk a pseudo-random game from each position to cover checks, pins and promotions.
            for (int ply = 0; ply < 60; ++ply)
            {
                const MoveList all = MoveGenerator{}.generate(board);
                const MoveList noisy = MoveGenerator{}.generate_noisy(board);
                std::vector<Move> expected;
                for (const auto& entry : all)
                {
                    if (is_noisy(entry.move))
                    {
                        expected.push_back(entry.move);
                    }
                }
                std::vector<Move> actual;
                for (const auto& entry : noisy)
                {
                    actual.push_back(entry.move);
                }
                ASSERT_EQ(actual, expected) << fen << " ply " << ply;
                ++positions;

                if (all.empty())
                {
                    break;
                }
                seed ^= seed << 13;
                seed ^= seed >> 7;
                seed ^= seed << 17;
                const Move move = (all.begin() + seed % all.size())->move;
                ASSERT_TRUE(board.make_move(move));
            }
        }
        EXPECT_GT(positions, 1000u);
    }

} // namespace
