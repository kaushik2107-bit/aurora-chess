#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "board.hpp"
#include "evaluation.hpp"
#include "movegen.hpp"

namespace aurora::chess
{

    inline constexpr std::size_t kPieceSquareHistoryBuckets = 12 * 64;
    inline constexpr std::size_t kNoPieceSquareHistory = kPieceSquareHistoryBuckets;
    // Quiet ("butterfly") history is indexed by side to move and the 16-bit move, so White and Black moves
    // between the same squares keep separate scores.
    inline constexpr std::size_t kButterflyHistorySize = std::size_t{2} << 16;

    [[nodiscard]] constexpr std::size_t butterfly_history_index(Color color, Move move) noexcept
    {
        return (static_cast<std::size_t>(color) << 16) | static_cast<std::size_t>(move);
    }

    [[nodiscard]] constexpr std::size_t piece_square_history_index(Piece piece, Square square) noexcept
    {
        if (piece == Piece::None || square == Square::NoSquare)
        {
            return kNoPieceSquareHistory;
        }

        return (static_cast<std::size_t>(piece) - 1) * 64 + static_cast<std::size_t>(square);
    }

    struct MoveOrdering
    {
        Move tt_move{0};
        Move counter_move{0};
        std::array<Move, 2> killers{};
        const std::vector<int>* history{nullptr};
        const std::vector<int>* continuation_history{nullptr};
        std::size_t previous_piece_square{kNoPieceSquareHistory};
    };

    // Which moves the caller wants. The narrower modes skip work for moves the caller would discard anyway:
    // Noisy drops quiet moves (no scoring or sorting of them), GoodNoisy also drops captures that lose
    // material (SEE < 0). The TT move and killers are still returned in every mode, whatever their kind.
    enum class PickMode
    {
        All,
        Noisy,
        GoodNoisy,
    };

    class MovePicker
    {
    public:
        MovePicker(const Board& board, MoveOrdering ordering = {}, PickMode mode = PickMode::All);

        [[nodiscard]] Move next();
        [[nodiscard]] bool generated_any() const noexcept;

    private:
        enum class Stage
        {
            TtMove,
            GoodNoisy,
            Killers,
            CounterMove,
            Quiets,
            BadNoisy,
            Done,
        };

        [[nodiscard]] bool contains(Move move) const noexcept;
        [[nodiscard]] Move next_from_scored(MoveList& moves);
        void score_moves();

        const Board& board_;
        MoveOrdering ordering_;
        MoveList moves_;
        MoveList good_noisy_;
        MoveList bad_noisy_;
        MoveList quiets_;
        PickMode mode_{PickMode::All};
        Stage stage_{Stage::TtMove};
        std::size_t killer_index_{0};
        bool generated_any_{false};
    };

    [[nodiscard]] bool is_noisy(Move move) noexcept;
    [[nodiscard]] bool is_good_noisy(const Board& board, Move move) noexcept;

} // namespace aurora::chess
