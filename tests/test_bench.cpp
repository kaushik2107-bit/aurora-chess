#include "bench.hpp"

#include "attacks.hpp"
#include "movegen.hpp"

#include <sstream>
#include <string>

#include <gtest/gtest.h>

namespace
{

    TEST(BenchTests, PositionsAreLegalAndPlayable)
    {
        constexpr aurora::chess::Bitboard kBackRanks = 0xFF000000000000FFull;
        for (const std::string_view fen : aurora::chess::bench_positions())
        {
            SCOPED_TRACE(std::string{fen});
            const aurora::chess::Board board{fen};
            const auto kings = board.piece_bb(aurora::chess::PieceType::King);
            EXPECT_EQ(aurora::chess::popcount(kings & board.occupancy(aurora::chess::Color::White)), 1u);
            EXPECT_EQ(aurora::chess::popcount(kings & board.occupancy(aurora::chess::Color::Black)), 1u);
            EXPECT_EQ(board.piece_bb(aurora::chess::PieceType::Pawn) & kBackRanks, 0u);
            EXPECT_FALSE(aurora::chess::is_in_check(board, ~board.side_to_move()));
            EXPECT_FALSE(aurora::chess::MoveGenerator{}.generate(board).empty());
        }
    }

    TEST(BenchTests, NodeCountIsDeterministicAndReportedForOpenBench)
    {
        std::ostringstream first_output;
        std::ostringstream second_output;

        const auto first = aurora::chess::run_bench(first_output, 3);
        const auto second = aurora::chess::run_bench(second_output, 3);

        EXPECT_GT(first.nodes, 0u);
        EXPECT_EQ(first.nodes, second.nodes);

        // OpenBench reads "<nodes> nodes <nps> nps" from the end of the output.
        const std::string text = first_output.str();
        const std::string expected = std::to_string(first.nodes) + " nodes " + std::to_string(first.nps) + " nps\n";
        ASSERT_GE(text.size(), expected.size());
        EXPECT_EQ(text.substr(text.size() - expected.size()), expected);
    }

} // namespace
