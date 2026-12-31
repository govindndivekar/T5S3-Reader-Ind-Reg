#pragma once

#include <array>
#include <cstdint>

enum class ChessPiece : uint8_t { None, Pawn, Knight, Bishop, Rook, Queen, King };

// A move in 16 bits. Squares are numbered from a1 = 0, b1 = 1, ... to h8 = 63.
struct ChessMove {
  uint8_t from = 0;
  uint8_t to = 0;  // for castling, the square that the king goes to
  ChessPiece promotion = ChessPiece::None;

  bool isValid() const { return from != to; }
  bool operator==(const ChessMove& other) const {
    return from == other.from && to == other.to && promotion == other.promotion;
  }
};

// A chess position and the rules for moving in it. Holds no pointers and copies cheaply.
class ChessPosition {
 public:
  static constexpr int SIZE = 8;
  static constexpr int SQUARES = SIZE * SIZE;
  static constexpr int NO_SQUARE = -1;
  static constexpr int MAX_MOVES = 256;  // no position has more than 218

  struct MoveList {
    std::array<ChessMove, MAX_MOVES> moves;
    int count = 0;

    void add(const ChessMove move) { moves[count++] = move; }
    const ChessMove* begin() const { return moves.data(); }
    const ChessMove* end() const { return moves.data() + count; }
  };

  // The start of a game.
  ChessPosition();

  bool isWhiteToMove() const { return whiteToMove; }
  ChessPiece getPiece(int square) const;
  bool isWhite(int square) const { return board[square] > 0; }
  // Positive for white pieces, negative for black ones, 0 for an empty square.
  int getSigned(int square) const { return board[square]; }
  // Moves since the last capture or pawn move, of both sides.
  int getQuietMoves() const { return quietMoves; }
  int getEnPassant() const { return enPassant; }

  bool isInCheck() const { return isAttacked(findKing(whiteToMove), !whiteToMove); }
  int findKing(bool white) const;
  bool isAttacked(int square, bool byWhite) const;
  bool isCapture(const ChessMove& move) const;
  // Neither side has enough pieces left to give mate.
  bool isDeadDraw() const;

  // The moves by the way the pieces go; some may leave the king in check.
  void listMoves(MoveList& list, bool capturesOnly = false) const;
  void listLegalMoves(MoveList& list) const;
  bool hasLegalMove() const;
  bool isLegal(const ChessMove& move) const;
  // Makes a move from listMoves() without checking it. Returns false if it leaves the own king in check.
  bool play(const ChessMove& move);

  // The same number for the same position with the same possible moves.
  uint64_t getKey() const;

 private:
  static constexpr uint8_t CASTLE_WHITE_SHORT = 1;
  static constexpr uint8_t CASTLE_WHITE_LONG = 2;
  static constexpr uint8_t CASTLE_BLACK_SHORT = 4;
  static constexpr uint8_t CASTLE_BLACK_LONG = 8;

  void listPawnMoves(MoveList& list, int square, bool capturesOnly) const;
  void listCastling(MoveList& list) const;

  std::array<int8_t, SQUARES> board{};
  bool whiteToMove = true;
  uint8_t castling = 15;
  int8_t enPassant = NO_SQUARE;  // the square behind a pawn that has just gone two steps
  uint16_t quietMoves = 0;

  friend struct ChessTestAccess;
};
