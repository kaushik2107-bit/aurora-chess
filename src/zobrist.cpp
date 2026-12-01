#include "zobrist.hpp"

#include "bitboard.hpp"

namespace aurora::chess
{

    Key zobrist::hash(const Board &board) noexcept
    {
        Key key = 0;
        for (std::size_t square_index = 0; square_index < 64; ++square_index)
        {
            const auto square = static_cast<Square>(square_index);
            const Piece piece = board.piece_on(square);
            if (piece != Piece::None)
            {
                key ^= piece_key(piece, square);
            }
        }

        if (board.side_to_move() == Color::Black)
        {
            key ^= side_key();
        }

        key ^= castling_key(board.castling_rights());
        key ^= en_passant_key(board.en_passant_square());

        return key;
    }

} // namespace aurora::chess
