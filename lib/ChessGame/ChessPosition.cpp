#include "ChessPosition.h"

#include <cstdlib>

namespace {
constexpr int SIZE = ChessPosition::SIZE;

struct Step {
  int8_t file;
  int8_t rank;
};
constexpr Step KNIGHT_STEPS[] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
// The straight ones first, then the diagonal ones.
constexpr Step LINES[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

constexpr int PAWN = static_cast<int>(ChessPiece::Pawn);
constexpr int KNIGHT = static_cast<int>(ChessPiece::Knight);
constexpr int BISHOP = static_cast<int>(ChessPiece::Bishop);
constexpr int ROOK = static_cast<int>(ChessPiece::Rook);
constexpr int QUEEN = static_cast<int>(ChessPiece::Queen);
constexpr int KING = static_cast<int>(ChessPiece::King);

int fileOf(const int square) { return square % SIZE; }
int rankOf(const int square) { return square / SIZE; }

// The square one step away, or NO_SQUARE beyond the edge.
int stepFrom(const int square, const Step step) {
  const int file = fileOf(square) + step.file;
  const int rank = rankOf(square) + step.rank;
  if (file < 0 || file >= SIZE || rank < 0 || rank >= SIZE) return ChessPosition::NO_SQUARE;
  return rank * SIZE + file;
}
}  // namespace

ChessPosition::ChessPosition() {
  constexpr int8_t BACK[SIZE] = {ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK};
  for (int file = 0; file < SIZE; ++file) {
    board[file] = BACK[file];
    board[SIZE + file] = PAWN;
    board[6 * SIZE + file] = -PAWN;
    board[7 * SIZE + file] = static_cast<int8_t>(-BACK[file]);
  }
}

ChessPiece ChessPosition::getPiece(const int square) const { return static_cast<ChessPiece>(std::abs(board[square])); }

int ChessPosition::findKing(const bool white) const {
  const int king = white ? KING : -KING;
  for (int square = 0; square < SQUARES; ++square) {
    if (board[square] == king) return square;
  }
  return NO_SQUARE;
}

bool ChessPosition::isAttacked(const int square, const bool byWhite) const {
  const int sign = byWhite ? 1 : -1;
  for (const Step step : KNIGHT_STEPS) {
    const int from = stepFrom(square, step);
    if (from != NO_SQUARE && board[from] == sign * KNIGHT) return true;
  }
  // A white pawn attacks upwards, so it stands below the square.
  for (const int8_t file : {-1, 1}) {
    const int from = stepFrom(square, {file, static_cast<int8_t>(-sign)});
    if (from != NO_SQUARE && board[from] == sign * PAWN) return true;
  }
  for (int line = 0; line < 8; ++line) {
    const int slider = line < 4 ? ROOK : BISHOP;
    int distance = 1;
    for (int from = stepFrom(square, LINES[line]); from != NO_SQUARE; from = stepFrom(from, LINES[line]), ++distance) {
      if (board[from] == 0) continue;
      const int piece = board[from] * sign;
      if (piece == slider || piece == QUEEN || (piece == KING && distance == 1)) return true;
      break;
    }
  }
  return false;
}

bool ChessPosition::isCapture(const ChessMove& move) const {
  return board[move.to] != 0 || (getPiece(move.from) == ChessPiece::Pawn && move.to == enPassant);
}

bool ChessPosition::isDeadDraw() const {
  int minorPieces = 0;
  for (const int piece : board) {
    const int kind = std::abs(piece);
    if (kind == PAWN || kind == ROOK || kind == QUEEN) return false;
    if (kind == KNIGHT || kind == BISHOP) minorPieces++;
  }
  return minorPieces <= 1;
}

void ChessPosition::listPawnMoves(MoveList& list, const int square, const bool capturesOnly) const {
  const int8_t up = whiteToMove ? 1 : -1;
  const int lastRank = whiteToMove ? SIZE - 1 : 0;
  const int startRank = whiteToMove ? 1 : SIZE - 2;
  const auto add = [&](const int to) {
    const auto from = static_cast<uint8_t>(square);
    if (rankOf(to) == lastRank) {
      for (const ChessPiece piece : {ChessPiece::Queen, ChessPiece::Knight, ChessPiece::Rook, ChessPiece::Bishop}) {
        list.add({from, static_cast<uint8_t>(to), piece});
      }
    } else {
      list.add({from, static_cast<uint8_t>(to)});
    }
  };
  for (const int8_t file : {-1, 1}) {
    const int to = stepFrom(square, {file, up});
    if (to == NO_SQUARE) continue;
    const bool enemy = whiteToMove ? board[to] < 0 : board[to] > 0;
    if (enemy || to == enPassant) add(to);
  }
  const int ahead = square + up * SIZE;
  if (board[ahead] != 0 || (capturesOnly && rankOf(ahead) != lastRank)) return;
  add(ahead);
  if (!capturesOnly && rankOf(square) == startRank && board[ahead + up * SIZE] == 0) add(ahead + up * SIZE);
}

void ChessPosition::listCastling(MoveList& list) const {
  const int king = whiteToMove ? 4 : 7 * SIZE + 4;
  const bool canShort = castling & (whiteToMove ? CASTLE_WHITE_SHORT : CASTLE_BLACK_SHORT);
  const bool canLong = castling & (whiteToMove ? CASTLE_WHITE_LONG : CASTLE_BLACK_LONG);
  if ((!canShort && !canLong) || isAttacked(king, !whiteToMove)) return;
  // The king may not pass an attacked square. Its last square is checked when the move is played.
  if (canShort && board[king + 1] == 0 && board[king + 2] == 0 && !isAttacked(king + 1, !whiteToMove)) {
    list.add({static_cast<uint8_t>(king), static_cast<uint8_t>(king + 2)});
  }
  if (canLong && board[king - 1] == 0 && board[king - 2] == 0 && board[king - 3] == 0 &&
      !isAttacked(king - 1, !whiteToMove)) {
    list.add({static_cast<uint8_t>(king), static_cast<uint8_t>(king - 2)});
  }
}

void ChessPosition::listMoves(MoveList& list, const bool capturesOnly) const {
  list.count = 0;
  const int sign = whiteToMove ? 1 : -1;
  for (int square = 0; square < SQUARES; ++square) {
    const int piece = board[square] * sign;
    if (piece <= 0) continue;
    const auto add = [&](const int to) {
      const int target = board[to] * sign;
      if (target < 0 || (target == 0 && !capturesOnly)) {
        list.add({static_cast<uint8_t>(square), static_cast<uint8_t>(to)});
      }
      return target == 0;
    };
    if (piece == PAWN) {
      listPawnMoves(list, square, capturesOnly);
    } else if (piece == KNIGHT) {
      for (const Step step : KNIGHT_STEPS) {
        const int to = stepFrom(square, step);
        if (to != NO_SQUARE) add(to);
      }
    } else {
      const int firstLine = piece == BISHOP ? 4 : 0;
      const int lastLine = piece == ROOK ? 4 : 8;
      for (int line = firstLine; line < lastLine; ++line) {
        int to = stepFrom(square, LINES[line]);
        while (to != NO_SQUARE && add(to) && piece != KING) to = stepFrom(to, LINES[line]);
      }
    }
  }
  if (!capturesOnly) listCastling(list);
}

void ChessPosition::listLegalMoves(MoveList& list) const {
  listMoves(list);
  int legal = 0;
  for (int i = 0; i < list.count; ++i) {
    ChessPosition next = *this;
    if (next.play(list.moves[i])) list.moves[legal++] = list.moves[i];
  }
  list.count = legal;
}

bool ChessPosition::hasLegalMove() const {
  MoveList list;
  listMoves(list);
  for (const ChessMove& move : list) {
    ChessPosition next = *this;
    if (next.play(move)) return true;
  }
  return false;
}

bool ChessPosition::isLegal(const ChessMove& move) const {
  MoveList list;
  listMoves(list);
  for (const ChessMove& listed : list) {
    if (listed == move) return ChessPosition(*this).play(move);
  }
  return false;
}

bool ChessPosition::play(const ChessMove& move) {
  const bool white = whiteToMove;
  const int sign = white ? 1 : -1;
  const int piece = board[move.from] * sign;
  const bool quiet = piece != PAWN && board[move.to] == 0;

  board[move.to] = board[move.from];
  board[move.from] = 0;
  if (piece == PAWN) {
    if (move.to == enPassant) board[move.to - sign * SIZE] = 0;
    if (move.promotion != ChessPiece::None) {
      board[move.to] = static_cast<int8_t>(sign * static_cast<int>(move.promotion));
    }
  } else if (piece == KING && std::abs(move.to - move.from) == 2) {
    const bool shortSide = move.to > move.from;
    const int rookFrom = shortSide ? move.to + 1 : move.to - 2;
    const int rookTo = shortSide ? move.to - 1 : move.to + 1;
    board[rookTo] = board[rookFrom];
    board[rookFrom] = 0;
  }

  enPassant = piece == PAWN && std::abs(move.to - move.from) == 2 * SIZE
                  ? static_cast<int8_t>((move.to + move.from) / 2)
                  : static_cast<int8_t>(NO_SQUARE);
  // A move from or to one of these squares moves or takes the king or the rook.
  for (const int square : {static_cast<int>(move.from), static_cast<int>(move.to)}) {
    if (square == 4) castling &= ~(CASTLE_WHITE_SHORT | CASTLE_WHITE_LONG);
    if (square == 7) castling &= ~CASTLE_WHITE_SHORT;
    if (square == 0) castling &= ~CASTLE_WHITE_LONG;
    if (square == 60) castling &= ~(CASTLE_BLACK_SHORT | CASTLE_BLACK_LONG);
    if (square == 63) castling &= ~CASTLE_BLACK_SHORT;
    if (square == 56) castling &= ~CASTLE_BLACK_LONG;
  }
  quietMoves = quiet ? quietMoves + 1 : 0;
  whiteToMove = !white;
  return !isAttacked(findKing(white), !white);
}

uint64_t ChessPosition::getKey() const {
  uint64_t key = 0xCBF29CE484222325u;  // FNV-1a
  const auto add = [&key](const int value) { key = (key ^ static_cast<uint8_t>(value)) * 0x100000001B3u; };
  for (const int piece : board) add(piece);
  add(whiteToMove);
  add(castling);
  // En passant only makes a difference if a pawn stands ready to take.
  int file = NO_SQUARE;
  if (enPassant != NO_SQUARE) {
    const int pawn = whiteToMove ? PAWN : -PAWN;
    for (const int8_t side : {-1, 1}) {
      const int from = stepFrom(enPassant, {side, static_cast<int8_t>(whiteToMove ? -1 : 1)});
      if (from != NO_SQUARE && board[from] == pawn) file = fileOf(enPassant);
    }
  }
  add(file);
  return key;
}
