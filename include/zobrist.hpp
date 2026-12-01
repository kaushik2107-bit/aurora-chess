#pragma once

#include "bitboard.hpp"
#include "board.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace aurora::chess
{

    namespace zobrist::detail
    {

        [[nodiscard]] inline constexpr std::uint64_t splitmix64(std::uint64_t value) noexcept
        {
            value += 0x9e3779b97f4a7c15ull;
            value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
            value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
            return value ^ (value >> 31);
        }

        [[nodiscard]] inline constexpr std::size_t piece_index(Piece piece) noexcept
        {
            return static_cast<std::size_t>(piece) - 1;
        }

        inline constexpr auto kPieceSquareKeys = []() constexpr
        {
            std::array<std::array<Key, 64>, 12> keys{};
            std::uint64_t seed = 0x9d39247e33776d41ull;
            for (auto &piece_keys : keys)
            {
                for (auto &key : piece_keys)
                {
                    seed = splitmix64(seed);
                    key = seed;
                }
            }
            return keys;
        }();

        inline constexpr auto kCastlingKeys = []() constexpr
        {
            std::array<Key, 16> keys{};
            std::uint64_t seed = 0x2af7398005aaa5c7ull;
            for (auto &key : keys)
            {
                seed = splitmix64(seed);
                key = seed;
            }
            return keys;
        }();

        inline constexpr auto kEnPassantFileKeys = []() constexpr
        {
            std::array<Key, 8> keys{};
            std::uint64_t seed = 0x44db015024623547ull;
            for (auto &key : keys)
            {
                seed = splitmix64(seed);
                key = seed;
            }
            return keys;
        }();

        inline constexpr Key kBlackToMoveKey = splitmix64(0xf8d626aaaf278509ull);

    } // namespace zobrist::detail

    namespace zobrist
    {

        [[nodiscard]] Key hash(const Board &board) noexcept;

        [[nodiscard]] inline Key piece_key(Piece piece, Square square) noexcept
        {
            return detail::kPieceSquareKeys[detail::piece_index(piece)][static_cast<std::size_t>(square)];
        }

        [[nodiscard]] inline Key castling_key(CastlingRights rights) noexcept
        {
            return detail::kCastlingKeys[static_cast<std::size_t>(rights) & 0x0F];
        }

        // Zero when there is no en passant square, so callers can XOR unconditionally.
        [[nodiscard]] inline Key en_passant_key(Square square) noexcept
        {
            return square == Square::NoSquare
                       ? 0
                       : detail::kEnPassantFileKeys[static_cast<std::size_t>(file_of(square))];
        }

        [[nodiscard]] inline Key side_key() noexcept
        {
            return detail::kBlackToMoveKey;
        }

    } // namespace zobrist

} // namespace aurora::chess
