#include "board.hpp"

#include "attacks.hpp"
#include "bitboard.hpp"
#include "helpers.hpp"
#include "movegen.hpp"
#include "zobrist.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace aurora::chess
{
    namespace
    {

        constexpr std::size_t square_index(Square square) noexcept
        {
            return static_cast<std::size_t>(square);
        }

        constexpr Square make_square(std::size_t index) noexcept
        {
            return static_cast<Square>(index);
        }

        constexpr CastlingRights remove_castling(CastlingRights rights, CastlingRights flag) noexcept
        {
            return static_cast<CastlingRights>(static_cast<int>(rights) & ~static_cast<int>(flag));
        }

        constexpr Piece make_piece(Color color, PieceType type) noexcept
        {
            if (color == Color::White)
            {
                switch (type)
                {
                case PieceType::Pawn:
                    return Piece::WhitePawn;
                case PieceType::Knight:
                    return Piece::WhiteKnight;
                case PieceType::Bishop:
                    return Piece::WhiteBishop;
                case PieceType::Rook:
                    return Piece::WhiteRook;
                case PieceType::Queen:
                    return Piece::WhiteQueen;
                case PieceType::King:
                    return Piece::WhiteKing;
                default:
                    return Piece::None;
                }
            }

            switch (type)
            {
            case PieceType::Pawn:
                return Piece::BlackPawn;
            case PieceType::Knight:
                return Piece::BlackKnight;
            case PieceType::Bishop:
                return Piece::BlackBishop;
            case PieceType::Rook:
                return Piece::BlackRook;
            case PieceType::Queen:
                return Piece::BlackQueen;
            case PieceType::King:
                return Piece::BlackKing;
            default:
                return Piece::None;
            }
        }

        constexpr PieceType promotion_type(MoveFlag flag) noexcept
        {
            switch (flag)
            {
            case MoveFlag::KnightPromotion:
            case MoveFlag::KnightPromotionCapture:
                return PieceType::Knight;
            case MoveFlag::BishopPromotion:
            case MoveFlag::BishopPromotionCapture:
                return PieceType::Bishop;
            case MoveFlag::RookPromotion:
            case MoveFlag::RookPromotionCapture:
                return PieceType::Rook;
            case MoveFlag::QueenPromotion:
            case MoveFlag::QueenPromotionCapture:
                return PieceType::Queen;
            default:
                return PieceType::Count;
            }
        }

        void add_removed(Board::DirtyPiece& dirty, Piece piece, Square square) noexcept
        {
            if (piece == Piece::None || dirty.removed_count >= Board::kMaxDirtyPieces)
            {
                return;
            }

            dirty.removed_pieces[dirty.removed_count] = piece;
            dirty.removed_squares[dirty.removed_count] = square;
            ++dirty.removed_count;
        }

        void add_added(Board::DirtyPiece& dirty, Piece piece, Square square) noexcept
        {
            if (piece == Piece::None || dirty.added_count >= Board::kMaxDirtyPieces)
            {
                return;
            }

            dirty.added_pieces[dirty.added_count] = piece;
            dirty.added_squares[dirty.added_count] = square;
            ++dirty.added_count;
        }

        std::string square_name(Square square)
        {
            if (square == Square::NoSquare)
            {
                return "-";
            }
            const auto index = square_index(square);
            std::string name;
            name.push_back(static_cast<char>('a' + (index % 8)));
            name.push_back(static_cast<char>('1' + (index / 8)));
            return name;
        }

        constexpr int sign(int value) noexcept
        {
            return (value > 0) - (value < 0);
        }

        constexpr bool is_orthogonal(int file_step, int rank_step) noexcept
        {
            return file_step == 0 || rank_step == 0;
        }

        bool slider_matches_ray(Piece piece, int file_step, int rank_step) noexcept
        {
            const auto type = piece_type(piece);
            if (type == PieceType::Queen)
            {
                return true;
            }
            return is_orthogonal(file_step, rank_step) ? type == PieceType::Rook : type == PieceType::Bishop;
        }

        // kBetween[a][b]: the squares strictly between a and b when they share a rank, file or diagonal.
        constexpr auto kBetween = []() constexpr
        {
            std::array<std::array<Bitboard, 64>, 64> table{};
            for (int a = 0; a < 64; ++a)
            {
                for (int b = 0; b < 64; ++b)
                {
                    const int df = (b % 8) - (a % 8);
                    const int dr = (b / 8) - (a / 8);
                    if (a == b || !(df == 0 || dr == 0 || df == dr || df == -dr))
                    {
                        continue;
                    }
                    const int file_step = (df > 0) - (df < 0);
                    const int rank_step = (dr > 0) - (dr < 0);
                    Bitboard squares = 0;
                    for (int f = a % 8 + file_step, r = a / 8 + rank_step; f != b % 8 || r != b / 8;
                         f += file_step, r += rank_step)
                    {
                        squares |= Bitboard{1} << (r * 8 + f);
                    }
                    table[static_cast<std::size_t>(a)][static_cast<std::size_t>(b)] = squares;
                }
            }
            return table;
        }();

        bool aligned(Square a, Square b, Square c) noexcept
        {
            const int af = file_of(a);
            const int ar = rank_of(a);
            const int bf = file_of(b);
            const int br = rank_of(b);
            const int cf = file_of(c);
            const int cr = rank_of(c);

            const int abf = bf - af;
            const int abr = br - ar;
            const int acf = cf - af;
            const int acr = cr - ar;

            if (abf == 0)
            {
                return acf == 0;
            }
            if (abr == 0)
            {
                return acr == 0;
            }
            return std::abs(abf) == std::abs(abr) && std::abs(acf) == std::abs(acr) && sign(abf) == sign(acf) &&
                   sign(abr) == sign(acr);
        }

    } // namespace

    Board::Board(std::string_view fen)
    {
        set_fen(fen);
    }

    Board::Board(const Board& other)
    {
        *this = other;
    }

    Board& Board::operator=(const Board& other)
    {
        if (this == &other)
        {
            return *this;
        }

        board_ = other.board_;
        pieces_ = other.pieces_;
        occupancy_ = other.occupancy_;
        all_occupancy_ = other.all_occupancy_;
        king_square_ = other.king_square_;
        checkers_ = other.checkers_;
        pinned_ = other.pinned_;
        pinners_ = other.pinners_;
        side_to_move_ = other.side_to_move_;
        castling_rights_ = other.castling_rights_;
        en_passant_square_ = other.en_passant_square_;
        halfmove_clock_ = other.halfmove_clock_;
        fullmove_number_ = other.fullmove_number_;
        key_ = other.key_;
        history_ = other.history_;
        null_move_depth_ = other.null_move_depth_;

        UndoState* previous = nullptr;
        for (auto& state : history_)
        {
            state.previous = previous;
            previous = &state;
        }
        current_state_ = previous;
        return *this;
    }

    void Board::clear()
    {
        board_.fill(Piece::None);
        pieces_.fill(0);
        occupancy_.fill(0);
        all_occupancy_ = 0;
        king_square_ = {Square::NoSquare, Square::NoSquare};
        checkers_ = 0;
        pinned_ = 0;
        pinners_ = 0;
        side_to_move_ = Color::White;
        castling_rights_ = CastlingRights::All;
        en_passant_square_ = Square::NoSquare;
        halfmove_clock_ = 0;
        fullmove_number_ = 1;
        key_ = 0;
        history_.clear();
        current_state_ = nullptr;
        null_move_depth_ = 0;
    }

    void Board::set_piece(Piece piece, Square square)
    {
        const auto idx = square_index(square);
        const auto previous = board_[idx];
        if (previous != Piece::None)
        {
            key_ ^= zobrist::piece_key(previous, square);
            const auto previous_type = piece_type(previous);
            pieces_[static_cast<std::size_t>(previous_type)] &= ~bit(square);
            occupancy_[static_cast<std::size_t>(piece_color(previous))] &= ~bit(square);
            all_occupancy_ &= ~bit(square);
            if (previous_type == PieceType::King)
            {
                king_square_[static_cast<std::size_t>(piece_color(previous))] = Square::NoSquare;
            }
        }

        board_[idx] = piece;
        if (piece != Piece::None)
        {
            key_ ^= zobrist::piece_key(piece, square);
            const auto type = piece_type(piece);
            pieces_[static_cast<std::size_t>(type)] |= bit(square);
            occupancy_[static_cast<std::size_t>(piece_color(piece))] |= bit(square);
            all_occupancy_ |= bit(square);
            if (type == PieceType::King)
            {
                king_square_[static_cast<std::size_t>(piece_color(piece))] = square;
            }
        }
    }

    void Board::set_fen(std::string_view fen)
    {
        clear();

        std::istringstream stream{std::string{fen}};
        std::string board_part;
        std::string side_part;
        std::string castling_part;
        std::string ep_part;
        std::string halfmove_part;
        std::string fullmove_part;

        if (!(stream >> board_part >> side_part >> castling_part >> ep_part >> halfmove_part >> fullmove_part))
        {
            throw std::invalid_argument("invalid FEN");
        }

        std::size_t file = 0;
        std::size_t rank = 7;
        for (char ch : board_part)
        {
            if (ch == '/')
            {
                --rank;
                file = 0;
            }
            else if (std::isdigit(static_cast<unsigned char>(ch)))
            {
                file += static_cast<std::size_t>(ch - '0');
            }
            else
            {
                const auto square = make_square(rank * 8 + file);
                set_piece(char_to_piece(ch), square);
                ++file;
            }
        }

        side_to_move_ = side_part == "w" ? Color::White : Color::Black;

        castling_rights_ = CastlingRights::None;
        for (char ch : castling_part)
        {
            switch (ch)
            {
            case 'K':
                castling_rights_ = static_cast<CastlingRights>(static_cast<int>(castling_rights_) |
                                                               static_cast<int>(CastlingRights::WhiteKingSide));
                break;
            case 'Q':
                castling_rights_ = static_cast<CastlingRights>(static_cast<int>(castling_rights_) |
                                                               static_cast<int>(CastlingRights::WhiteQueenSide));
                break;
            case 'k':
                castling_rights_ = static_cast<CastlingRights>(static_cast<int>(castling_rights_) |
                                                               static_cast<int>(CastlingRights::BlackKingSide));
                break;
            case 'q':
                castling_rights_ = static_cast<CastlingRights>(static_cast<int>(castling_rights_) |
                                                               static_cast<int>(CastlingRights::BlackQueenSide));
                break;
            default:
                break;
            }
        }

        if (ep_part == "-")
        {
            en_passant_square_ = Square::NoSquare;
        }
        else if (ep_part.size() == 2 && ep_part[0] >= 'a' && ep_part[0] <= 'h' && ep_part[1] >= '1' &&
                 ep_part[1] <= '8')
        {
            en_passant_square_ =
                capturable_en_passant(static_cast<Square>((ep_part[1] - '1') * 8 + (ep_part[0] - 'a')));
        }
        else
        {
            throw std::invalid_argument("invalid en passant square");
        }

        halfmove_clock_ = static_cast<std::uint32_t>(std::stoul(halfmove_part));
        fullmove_number_ = static_cast<std::uint32_t>(std::stoul(fullmove_part));
        update_state();
    }

    std::string Board::fen() const
    {
        std::ostringstream stream;
        for (std::size_t rank = 7; rank != static_cast<std::size_t>(-1); --rank)
        {
            std::size_t empty = 0;
            for (std::size_t file = 0; file < 8; ++file)
            {
                const auto square = static_cast<Square>(rank * 8 + file);
                const auto piece = board_[static_cast<std::size_t>(square)];
                if (piece == Piece::None)
                {
                    ++empty;
                }
                else
                {
                    if (empty != 0)
                    {
                        stream << empty;
                        empty = 0;
                    }
                    stream << piece_to_char(piece);
                }
            }
            if (empty != 0)
            {
                stream << empty;
            }
            if (rank != 0)
            {
                stream << '/';
            }
        }
        stream << ' ' << (side_to_move_ == Color::White ? 'w' : 'b') << ' ';
        if (castling_rights_ == CastlingRights::None)
        {
            stream << '-';
        }
        else
        {
            if (static_cast<int>(castling_rights_) & static_cast<int>(CastlingRights::WhiteKingSide))
            {
                stream << 'K';
            }
            if (static_cast<int>(castling_rights_) & static_cast<int>(CastlingRights::WhiteQueenSide))
            {
                stream << 'Q';
            }
            if (static_cast<int>(castling_rights_) & static_cast<int>(CastlingRights::BlackKingSide))
            {
                stream << 'k';
            }
            if (static_cast<int>(castling_rights_) & static_cast<int>(CastlingRights::BlackQueenSide))
            {
                stream << 'q';
            }
        }
        stream << ' ' << square_name(en_passant_square_) << ' ';
        stream << halfmove_clock_ << ' ' << fullmove_number_;
        return stream.str();
    }

    Piece Board::piece_on(Square square) const noexcept
    {
        return board_[static_cast<std::size_t>(square)];
    }

    bool Board::is_empty(Square square) const noexcept
    {
        return board_[static_cast<std::size_t>(square)] == Piece::None;
    }

    Bitboard Board::piece_bb(PieceType type) const noexcept
    {
        return pieces_[static_cast<std::size_t>(type)];
    }

    Bitboard Board::occupancy(Color color) const noexcept
    {
        return occupancy_[static_cast<std::size_t>(color)];
    }

    Bitboard Board::all_occupancy() const noexcept
    {
        return all_occupancy_;
    }

    Color Board::side_to_move() const noexcept
    {
        return side_to_move_;
    }

    CastlingRights Board::castling_rights() const noexcept
    {
        return castling_rights_;
    }

    Square Board::en_passant_square() const noexcept
    {
        return en_passant_square_;
    }

    std::uint32_t Board::halfmove_clock() const noexcept
    {
        return halfmove_clock_;
    }

    std::uint32_t Board::fullmove_number() const noexcept
    {
        return fullmove_number_;
    }

    Key Board::key() const noexcept
    {
        return key_;
    }

    Key Board::key_after(Move move) const noexcept
    {
        const Square from = move_from(move);
        const Square to = move_to(move);
        const Piece moved = piece_on(from);
        Key key = key_ ^ zobrist::side_key() ^ zobrist::en_passant_key(en_passant_square_);
        if (moved != Piece::None)
        {
            key ^= zobrist::piece_key(moved, from) ^ zobrist::piece_key(moved, to);
        }
        if (const Piece captured = piece_on(to); captured != Piece::None)
        {
            key ^= zobrist::piece_key(captured, to);
        }
        return key;
    }

    Square Board::king_square(Color color) const noexcept
    {
        return king_square_[static_cast<std::size_t>(color)];
    }

    Bitboard Board::checkers() const noexcept
    {
        return checkers_;
    }

    Bitboard Board::pinned() const noexcept
    {
        return pinned_;
    }

    Bitboard Board::pinners() const noexcept
    {
        return pinners_;
    }

    const Board::DirtyPiece& Board::last_dirty_piece() const noexcept
    {
        static constexpr DirtyPiece kEmptyDirtyPiece{};
        return current_state_ == nullptr ? kEmptyDirtyPiece : current_state_->dirty_piece;
    }

    std::uint32_t Board::repetition_count() const noexcept
    {
        std::uint32_t count = 1;
        if (null_move_depth_ != 0 || current_state_ == nullptr || halfmove_clock_ < 4)
        {
            return count;
        }

        const UndoState* state = current_state_;
        for (std::size_t offset = 1; state != nullptr && offset < halfmove_clock_; ++offset)
        {
            state = state->previous;
            if (state == nullptr || state->null_move)
            {
                break;
            }
            if ((offset & 1U) != 0 && state->key == key_)
            {
                ++count;
            }
        }
        return count;
    }

    bool Board::is_repetition(std::uint32_t occurrences) const noexcept
    {
        if (occurrences <= 1)
        {
            return true;
        }
        return repetition_count() >= occurrences;
    }

    bool Board::is_fifty_move_rule_draw() const noexcept
    {
        if (null_move_depth_ != 0 || halfmove_clock_ < 100)
        {
            return false;
        }
        // Checkmate on the move that reaches the limit still wins (FIDE 9.3). Only positions in check can be mate,
        // so the move generation here is rare.
        return checkers_ == 0 || !MoveGenerator{}.generate(*this).empty();
    }

    bool Board::has_insufficient_material() const noexcept
    {
        if (piece_bb(PieceType::Pawn) != 0 || piece_bb(PieceType::Rook) != 0 || piece_bb(PieceType::Queen) != 0)
        {
            return false;
        }

        const Bitboard knights = piece_bb(PieceType::Knight);
        const Bitboard bishops = piece_bb(PieceType::Bishop);
        const std::uint32_t minor_count = popcount(knights | bishops);
        if (minor_count <= 1)
        {
            return true;
        }

        if (knights != 0)
        {
            return false;
        }

        bool light_square_bishop = false;
        bool dark_square_bishop = false;
        Bitboard remaining = bishops;
        while (remaining != 0)
        {
            const auto square = static_cast<Square>(lsb_index(remaining));
            if (((file_of(square) + rank_of(square)) & 1) == 0)
            {
                dark_square_bishop = true;
            }
            else
            {
                light_square_bishop = true;
            }
            if (light_square_bishop && dark_square_bishop)
            {
                return false;
            }
            remaining &= remaining - 1;
        }
        return true;
    }

    DrawReason Board::draw_reason() const noexcept
    {
        if (is_fifty_move_rule_draw())
        {
            return DrawReason::FiftyMoveRule;
        }
        if (is_repetition())
        {
            return DrawReason::Repetition;
        }
        if (has_insufficient_material())
        {
            return DrawReason::InsufficientMaterial;
        }
        return DrawReason::None;
    }

    bool Board::is_draw() const noexcept
    {
        return draw_reason() != DrawReason::None;
    }

    bool Board::is_search_draw(std::size_t ply) const noexcept
    {
        if (is_fifty_move_rule_draw() || has_insufficient_material())
        {
            return true;
        }
        if (null_move_depth_ != 0 || current_state_ == nullptr || halfmove_clock_ < 4)
        {
            return false;
        }

        std::uint32_t count = 1;
        const UndoState* state = current_state_;
        for (std::size_t offset = 1; state != nullptr && offset < halfmove_clock_; ++offset)
        {
            state = state->previous;
            if (state == nullptr || state->null_move)
            {
                break;
            }
            if ((offset & 1U) != 0 && state->key == key_)
            {
                // The repeated position is offset + 1 plies back: inside the search if that is within ply.
                if (offset + 1 <= ply || ++count >= 3)
                {
                    return true;
                }
            }
        }
        return false;
    }

    Square Board::capturable_en_passant(Square square) const noexcept
    {
        if (square == Square::NoSquare)
        {
            return square;
        }
        // Pawns of the side to move that attack the square are exactly those a pawn of the other colour on the
        // square would attack.
        const Bitboard capturers = pawn_attacks(square, ~side_to_move_) &
                                   pieces_[static_cast<std::size_t>(PieceType::Pawn)] &
                                   occupancy_[static_cast<std::size_t>(side_to_move_)];
        return capturers != 0 ? square : Square::NoSquare;
    }

    void Board::update_state() noexcept
    {
        key_ = zobrist::hash(*this);
        update_checks_and_pins();
    }

    void Board::update_checks_and_pins() noexcept
    {
        checkers_ = 0;
        pinned_ = 0;
        pinners_ = 0;

        const Square king = king_square(side_to_move_);
        if (king == Square::NoSquare)
        {
            return;
        }

        const Color them = ~side_to_move_;
        checkers_ = attackers_to(*this, king, all_occupancy_, them);

        // An enemy slider pins a piece when that piece is the only one between it and our king.
        const Bitboard their = occupancy_[static_cast<std::size_t>(them)];
        const Bitboard queens = pieces_[static_cast<std::size_t>(PieceType::Queen)];
        const Bitboard rook_like = (pieces_[static_cast<std::size_t>(PieceType::Rook)] | queens) & their;
        const Bitboard bishop_like = (pieces_[static_cast<std::size_t>(PieceType::Bishop)] | queens) & their;
        Bitboard snipers = (rook_attacks(king, their) & rook_like) | (bishop_attacks(king, their) & bishop_like);
        const Bitboard ours = occupancy_[static_cast<std::size_t>(side_to_move_)];
        while (snipers != 0)
        {
            const auto sniper = static_cast<Square>(lsb_index(snipers));
            snipers &= snipers - 1;
            const Bitboard blockers =
                kBetween[static_cast<std::size_t>(king)][static_cast<std::size_t>(sniper)] & all_occupancy_;
            if (blockers != 0 && (blockers & (blockers - 1)) == 0 && (blockers & ours) != 0)
            {
                pinned_ |= blockers;
                pinners_ |= bit(sniper);
            }
        }
    }

    bool Board::legal(Move move) const
    {
        const auto from = move_from(move);
        const auto to = move_to(move);
        const auto flag = move_flag(move);
        const auto moving = piece_on(from);
        if (moving == Piece::None || piece_color(moving) != side_to_move_)
        {
            return false;
        }

        const auto us = side_to_move_;
        const auto them = ~us;
        const Square king = king_square(us);

        if (flag == MoveFlag::EnPassant)
        {
            const auto captured_square = static_cast<Square>(static_cast<int>(to) + (us == Color::White ? -8 : 8));
            const Bitboard occupancy_after = (all_occupancy_ & ~bit(from) & ~bit(captured_square)) | bit(to);
            return (attackers_to(*this, king, occupancy_after, them) &
                    ((pieces_[static_cast<std::size_t>(PieceType::Bishop)] |
                      pieces_[static_cast<std::size_t>(PieceType::Rook)] |
                      pieces_[static_cast<std::size_t>(PieceType::Queen)]) &
                     occupancy_[static_cast<std::size_t>(them)])) == 0;
        }

        if (is_castle(flag))
        {
            const int step = to > from ? 1 : -1;
            for (int square = static_cast<int>(from); square != static_cast<int>(to) + step; square += step)
            {
                if (attackers_to(*this, static_cast<Square>(square), all_occupancy_, them) != 0)
                {
                    return false;
                }
            }
            return true;
        }

        if (piece_type(moving) == PieceType::King)
        {
            const Bitboard occupancy_after = (all_occupancy_ & ~bit(from)) & ~bit(to);
            return attackers_to(*this, to, occupancy_after, them) == 0;
        }

        return (pinned_ & bit(from)) == 0 || aligned(king, from, to);
    }

    bool Board::gives_check(Move move) const noexcept
    {
        const Square from = move_from(move);
        const Square to = move_to(move);
        const MoveFlag flag = move_flag(move);
        const Color us = side_to_move_;
        const Square king = king_square(~us);
        if (king == Square::NoSquare)
        {
            return false;
        }

        // Build our piece sets and the occupancy as they will be after the move, then ask whether any of our
        // pieces attacks the enemy king. This covers direct, discovered, promotion, en passant and castling checks.
        const auto type_bb = [&](PieceType type) noexcept
        { return pieces_[static_cast<std::size_t>(type)] & occupancy_[static_cast<std::size_t>(us)]; };
        Bitboard pawns = type_bb(PieceType::Pawn);
        Bitboard knights = type_bb(PieceType::Knight);
        Bitboard bishops = type_bb(PieceType::Bishop);
        Bitboard rooks = type_bb(PieceType::Rook);
        Bitboard queens = type_bb(PieceType::Queen);
        Bitboard occupancy = (all_occupancy_ & ~bit(from)) | bit(to);

        const PieceType placed = is_promotion(flag) ? promotion_type(flag) : piece_type(piece_on(from));
        const Bitboard from_to = bit(from) | bit(to);
        switch (placed)
        {
        case PieceType::Pawn:
            pawns ^= from_to;
            break;
        case PieceType::Knight:
            knights = (knights & ~bit(from)) | bit(to);
            pawns &= ~bit(from);
            break;
        case PieceType::Bishop:
            bishops = (bishops & ~bit(from)) | bit(to);
            pawns &= ~bit(from);
            break;
        case PieceType::Rook:
            rooks = (rooks & ~bit(from)) | bit(to);
            pawns &= ~bit(from);
            break;
        case PieceType::Queen:
            queens = (queens & ~bit(from)) | bit(to);
            pawns &= ~bit(from);
            break;
        default:
            break;
        }

        if (flag == MoveFlag::EnPassant)
        {
            occupancy &= ~bit(static_cast<Square>(static_cast<int>(to) + (us == Color::White ? -8 : 8)));
        }
        else if (is_castle(flag))
        {
            const bool king_side = flag == MoveFlag::KingCastle;
            const Square rook_from = us == Color::White ? (king_side ? Square::H1 : Square::A1)
                                                        : (king_side ? Square::H8 : Square::A8);
            const Square rook_to = us == Color::White ? (king_side ? Square::F1 : Square::D1)
                                                      : (king_side ? Square::F8 : Square::D8);
            occupancy = (occupancy & ~bit(rook_from)) | bit(rook_to);
            rooks = (rooks & ~bit(rook_from)) | bit(rook_to);
        }

        return (pawn_attacks(king, ~us) & pawns) != 0 || (knight_attacks(king) & knights) != 0 ||
               (bishop_attacks(king, occupancy) & (bishops | queens)) != 0 ||
               (rook_attacks(king, occupancy) & (rooks | queens)) != 0;
    }

    bool Board::make_move(Move move)
    {
        history_.emplace_back();
        if (!make_move(move, history_.back()))
        {
            history_.pop_back();
            return false;
        }
        history_.back().owned = true;
        return true;
    }

    bool Board::make_move(Move move, UndoState& state)
    {
        const auto from = move_from(move);
        const auto to = move_to(move);
        const auto flag = move_flag(move);
        const auto moving = piece_on(from);
        if (moving == Piece::None || piece_color(moving) != side_to_move_)
        {
            return false;
        }

        const auto us = side_to_move_;
        const auto them = ~us;
        const auto moving_type = piece_type(moving);
        const auto captured = flag == MoveFlag::EnPassant
                                  ? piece_on(static_cast<Square>(static_cast<int>(to) + (us == Color::White ? -8 : 8)))
                                  : piece_on(to);

        if (captured != Piece::None && piece_color(captured) == us)
        {
            return false;
        }

        const auto captured_square = flag == MoveFlag::EnPassant
                                         ? static_cast<Square>(static_cast<int>(to) + (us == Color::White ? -8 : 8))
                                         : to;
        DirtyPiece dirty;
        add_removed(dirty, moving, from);
        add_removed(dirty, captured, captured_square);

        Piece placed = moving;
        if (is_promotion(flag))
        {
            placed = make_piece(us, promotion_type(flag));
        }
        add_added(dirty, placed, to);

        if (flag == MoveFlag::KingCastle)
        {
            const Square rook_from = us == Color::White ? Square::H1 : Square::H8;
            const Square rook_to = us == Color::White ? Square::F1 : Square::F8;
            add_removed(dirty, us == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_from);
            add_added(dirty, us == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_to);
        }
        else if (flag == MoveFlag::QueenCastle)
        {
            const Square rook_from = us == Color::White ? Square::A1 : Square::A8;
            const Square rook_to = us == Color::White ? Square::D1 : Square::D8;
            add_removed(dirty, us == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_from);
            add_added(dirty, us == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_to);
        }

        state = UndoState{false,
                                              false,
                                              move,
                                              moving,
                                              captured,
                                              captured_square,
                                              castling_rights_,
                                              en_passant_square_,
                                              halfmove_clock_,
                                              fullmove_number_,
                                              side_to_move_,
                                              key_,
                                              dirty,
                                              current_state_};
        state.checkers = checkers_;
        state.pinned = pinned_;
        state.pinners = pinners_;
        current_state_ = &state;
        key_ ^= zobrist::castling_key(castling_rights_) ^ zobrist::en_passant_key(en_passant_square_);

        if (moving_type == PieceType::King)
        {
            if (us == Color::White)
            {
                castling_rights_ = remove_castling(remove_castling(castling_rights_, CastlingRights::WhiteKingSide),
                                                   CastlingRights::WhiteQueenSide);
            }
            else
            {
                castling_rights_ = remove_castling(remove_castling(castling_rights_, CastlingRights::BlackKingSide),
                                                   CastlingRights::BlackQueenSide);
            }
        }
        else if (moving_type == PieceType::Rook)
        {
            if (from == Square::A1)
            {
                castling_rights_ = remove_castling(castling_rights_, CastlingRights::WhiteQueenSide);
            }
            else if (from == Square::H1)
            {
                castling_rights_ = remove_castling(castling_rights_, CastlingRights::WhiteKingSide);
            }
            else if (from == Square::A8)
            {
                castling_rights_ = remove_castling(castling_rights_, CastlingRights::BlackQueenSide);
            }
            else if (from == Square::H8)
            {
                castling_rights_ = remove_castling(castling_rights_, CastlingRights::BlackKingSide);
            }
        }

        if (to == Square::A1)
        {
            castling_rights_ = remove_castling(castling_rights_, CastlingRights::WhiteQueenSide);
        }
        else if (to == Square::H1)
        {
            castling_rights_ = remove_castling(castling_rights_, CastlingRights::WhiteKingSide);
        }
        else if (to == Square::A8)
        {
            castling_rights_ = remove_castling(castling_rights_, CastlingRights::BlackQueenSide);
        }
        else if (to == Square::H8)
        {
            castling_rights_ = remove_castling(castling_rights_, CastlingRights::BlackKingSide);
        }

        set_piece(Piece::None, from);

        if (flag == MoveFlag::EnPassant)
        {
            const auto captured_square = static_cast<Square>(static_cast<int>(to) + (us == Color::White ? -8 : 8));
            set_piece(Piece::None, captured_square);
        }

        set_piece(placed, to);

        if (flag == MoveFlag::KingCastle)
        {
            if (us == Color::White)
            {
                set_piece(Piece::None, Square::H1);
                set_piece(Piece::WhiteRook, Square::F1);
            }
            else
            {
                set_piece(Piece::None, Square::H8);
                set_piece(Piece::BlackRook, Square::F8);
            }
        }
        else if (flag == MoveFlag::QueenCastle)
        {
            if (us == Color::White)
            {
                set_piece(Piece::None, Square::A1);
                set_piece(Piece::WhiteRook, Square::D1);
            }
            else
            {
                set_piece(Piece::None, Square::A8);
                set_piece(Piece::BlackRook, Square::D8);
            }
        }

        en_passant_square_ = Square::NoSquare;

        halfmove_clock_ =
            moving_type == PieceType::Pawn || is_capture(flag) || captured != Piece::None ? 0 : halfmove_clock_ + 1;
        if (us == Color::Black)
        {
            ++fullmove_number_;
        }
        side_to_move_ = them;
        if (flag == MoveFlag::DoublePawnPush)
        {
            // Only record the square when a capture is possible, so positions that differ only by an unusable
            // en passant square hash and repeat as the same position.
            en_passant_square_ = capturable_en_passant(
                static_cast<Square>((static_cast<int>(from) + static_cast<int>(to)) / 2));
        }
        key_ ^= zobrist::castling_key(castling_rights_) ^ zobrist::en_passant_key(en_passant_square_) ^
                zobrist::side_key();
        update_checks_and_pins();
        return true;
    }

    bool Board::make_null_move()
    {
        history_.emplace_back();
        if (!make_null_move(history_.back()))
        {
            history_.pop_back();
            return false;
        }
        history_.back().owned = true;
        return true;
    }

    bool Board::make_null_move(UndoState& state)
    {
        if (checkers_ != 0)
        {
            return false;
        }

        const Color us = side_to_move_;
        state = UndoState{true,
                                              false,
                                              0,
                                              Piece::None,
                                              Piece::None,
                                              Square::NoSquare,
                                              castling_rights_,
                                              en_passant_square_,
                                              halfmove_clock_,
                                              fullmove_number_,
                                              side_to_move_,
                                              key_,
                                              {},
                                              current_state_};
        state.checkers = checkers_;
        state.pinned = pinned_;
        state.pinners = pinners_;
        current_state_ = &state;

        key_ ^= zobrist::en_passant_key(en_passant_square_) ^ zobrist::side_key();
        en_passant_square_ = Square::NoSquare;
        ++null_move_depth_;
        ++halfmove_clock_;
        if (us == Color::Black)
        {
            ++fullmove_number_;
        }
        side_to_move_ = ~side_to_move_;
        update_checks_and_pins();
        return true;
    }

    bool Board::undo_move()
    {
        if (current_state_ == nullptr)
        {
            return false;
        }

        const UndoState state = *current_state_;
        current_state_ = state.previous;
        if (state.owned)
        {
            history_.pop_back();
        }
        if (state.null_move)
        {
            castling_rights_ = state.castling_rights;
            en_passant_square_ = state.en_passant_square;
            halfmove_clock_ = state.halfmove_clock;
            fullmove_number_ = state.fullmove_number;
            side_to_move_ = state.side_to_move;
            if (null_move_depth_ != 0)
            {
                --null_move_depth_;
            }
            restore_check_state(state);
            return true;
        }

        const Square from = move_from(state.move);
        const Square to = move_to(state.move);
        const MoveFlag flag = move_flag(state.move);

        if (is_castle(flag))
        {
            if (flag == MoveFlag::KingCastle)
            {
                const Square rook_from = state.side_to_move == Color::White ? Square::H1 : Square::H8;
                const Square rook_to = state.side_to_move == Color::White ? Square::F1 : Square::F8;
                set_piece(Piece::None, rook_to);
                set_piece(state.side_to_move == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_from);
            }
            else
            {
                const Square rook_from = state.side_to_move == Color::White ? Square::A1 : Square::A8;
                const Square rook_to = state.side_to_move == Color::White ? Square::D1 : Square::D8;
                set_piece(Piece::None, rook_to);
                set_piece(state.side_to_move == Color::White ? Piece::WhiteRook : Piece::BlackRook, rook_from);
            }
        }

        set_piece(Piece::None, to);
        set_piece(state.moved, from);

        if (state.captured != Piece::None)
        {
            set_piece(state.captured, state.captured_square);
        }

        castling_rights_ = state.castling_rights;
        en_passant_square_ = state.en_passant_square;
        halfmove_clock_ = state.halfmove_clock;
        fullmove_number_ = state.fullmove_number;
        side_to_move_ = state.side_to_move;
        restore_check_state(state);
        return true;
    }

    void Board::restore_check_state(const UndoState& state) noexcept
    {
        key_ = state.key;
        checkers_ = state.checkers;
        pinned_ = state.pinned;
        pinners_ = state.pinners;
    }

} // namespace aurora::chess
