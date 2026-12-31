#include "ChessEngine.h"

#include <algorithm>
#include <cstdlib>
#include <memory>

namespace {
constexpr int SIZE = ChessPosition::SIZE;
constexpr int SQUARES = ChessPosition::SQUARES;
constexpr int INFINITE = 32000;
constexpr int MATE = 30000;
constexpr int MAX_PLY = 24;
constexpr int POOL_SIZE = 3072;
constexpr int VALUES[] = {0, 100, 320, 330, 500, 900, 0};
constexpr int STOP_CHECK_NODES = 256;

int valueOf(const ChessPiece piece) { return VALUES[static_cast<int>(piece)]; }

// 0 in the four middle squares, 3 at the edge.
int distanceFromMiddle(const int square) {
  const int file = square % SIZE;
  const int rank = square / SIZE;
  return std::max(std::max(3 - file, file - 4), std::max(3 - rank, rank - 4));
}

class Search {
 public:
  Search(const std::vector<uint64_t>& earlierKeys, const std::function<bool()>& shouldStop)
      : earlierKeys(earlierKeys), shouldStop(shouldStop) {}

  ChessMove findMove(const ChessPosition& position, const ChessEngine::Limits limits, uint32_t seed) {
    ChessPosition::MoveList& legal = scratch;
    position.listLegalMoves(legal);
    if (legal.count == 0) return {};
    std::vector<ChessMove> moves(legal.begin(), legal.end());
    std::stable_sort(moves.begin(), moves.end(), [&](const ChessMove& a, const ChessMove& b) {
      return orderOf(position, a, 0) > orderOf(position, b, 0);
    });
    if (moves.size() == 1) return moves.front();

    // Each move gets a small bonus of its own, so that games differ and the lower levels make mistakes.
    std::vector<int> bonuses(moves.size());
    for (int& bonus : bonuses) {
      seed = seed * 1664525u + 1013904223u;
      bonus = static_cast<int>((static_cast<uint64_t>(seed) * (limits.carelessness + 1)) >> 32);
    }

    ChessMove best = moves.front();
    for (int depth = 1; depth <= std::min(limits.depth, MAX_PLY / 2); ++depth) {
      int bestValue = -INFINITE;
      size_t bestIndex = 0;
      for (size_t i = 0; i < moves.size(); ++i) {
        ChessPosition next = position;
        next.play(moves[i]);
        // Only a value above this one matters.
        const int floor = std::max(-INFINITE, bestValue - bonuses[i]);
        int value = 0;
        const bool repeats = std::find(earlierKeys.begin(), earlierKeys.end(), next.getKey()) != earlierKeys.end();
        if (!repeats) value = -search(next, depth - 1, 1, -INFINITE, -floor);
        if (stopped) break;
        value += bonuses[i];
        if (value > bestValue) {
          bestValue = value;
          bestIndex = i;
        }
      }
      // If the time was up in the first move of this round, bestIndex is still that move: the best of the last round.
      best = moves[bestIndex];
      if (stopped || std::abs(bestValue) > MATE - MAX_PLY - limits.carelessness) break;
      // The best move goes first in the next round, which makes that much faster.
      std::rotate(moves.begin(), moves.begin() + bestIndex, moves.begin() + bestIndex + 1);
      std::rotate(bonuses.begin(), bonuses.begin() + bestIndex, bonuses.begin() + bestIndex + 1);
    }
    return best;
  }

 private:
  struct Entry {
    ChessMove move;
    int16_t order;
  };

  // The most promising moves first: captures of valuable pieces by cheap ones, then moves that were good elsewhere.
  int orderOf(const ChessPosition& position, const ChessMove& move, const int ply) const {
    int order = 0;
    if (position.isCapture(move)) {
      const ChessPiece taken = position.getPiece(move.to);
      const int value = taken == ChessPiece::None ? valueOf(ChessPiece::Pawn) : valueOf(taken);
      order = 10000 + 8 * value - valueOf(position.getPiece(move.from)) / 10;
    } else if (move == killers[ply][0] || move == killers[ply][1]) {
      order = 9000;
    } else {
      order = 10 * (distanceFromMiddle(move.from) - distanceFromMiddle(move.to));
    }
    if (move.promotion == ChessPiece::Queen) order += 9000;
    return order;
  }

  // Puts the moves of a position on the pool and returns where they start.
  int pushMoves(const ChessPosition& position, const int ply, const bool capturesOnly) {
    position.listMoves(scratch, capturesOnly);
    const int start = poolUsed;
    for (const ChessMove& move : scratch) {
      pool[poolUsed++] = {move, static_cast<int16_t>(std::min(orderOf(position, move, ply), 32767))};
    }
    return start;
  }

  ChessMove takeBest(const int index) {
    int best = index;
    for (int i = index + 1; i < poolUsed; ++i) {
      if (pool[i].order > pool[best].order) best = i;
    }
    std::swap(pool[index], pool[best]);
    return pool[index].move;
  }

  bool isOutOfSpace(const int ply) const {
    return ply >= MAX_PLY - 1 || poolUsed + ChessPosition::MAX_MOVES > POOL_SIZE;
  }

  bool countNode() {
    if (++nodes % STOP_CHECK_NODES == 0 && shouldStop()) stopped = true;
    return !stopped;
  }

  int search(const ChessPosition& position, const int depth, const int ply, int alpha, const int beta) {
    if (position.getQuietMoves() >= 100 || position.isDeadDraw()) return 0;
    const bool inCheck = position.isInCheck();
    // A check is answered before the position is judged.
    if (depth <= 0 && !inCheck) return searchCaptures(position, ply, alpha, beta);
    if (isOutOfSpace(ply)) return ChessEngine::evaluate(position);
    if (!countNode()) return 0;

    const int start = pushMoves(position, ply, false);
    const int end = poolUsed;
    int best = -INFINITE;
    for (int i = start; i < end; ++i) {
      const ChessMove move = takeBest(i);
      ChessPosition next = position;
      if (!next.play(move)) continue;
      const int value = -search(next, depth - 1, ply + 1, -beta, -alpha);
      if (stopped) break;
      best = std::max(best, value);
      alpha = std::max(alpha, value);
      if (alpha >= beta) {
        if (!position.isCapture(move) && !(move == killers[ply][0])) {
          killers[ply][1] = killers[ply][0];
          killers[ply][0] = move;
        }
        break;
      }
    }
    poolUsed = start;
    if (stopped) return 0;
    // No legal move: mate, the sooner the worse, or stalemate.
    if (best == -INFINITE) return inCheck ? ply - MATE : 0;
    return best;
  }

  int searchCaptures(const ChessPosition& position, const int ply, int alpha, const int beta) {
    int best = ChessEngine::evaluate(position);
    if (best >= beta || isOutOfSpace(ply) || !countNode()) return best;
    alpha = std::max(alpha, best);
    const int start = pushMoves(position, ply, true);
    const int end = poolUsed;
    for (int i = start; i < end; ++i) {
      const ChessMove move = takeBest(i);
      ChessPosition next = position;
      if (!next.play(move)) continue;
      const int value = -searchCaptures(next, ply + 1, -beta, -alpha);
      if (stopped) break;
      best = std::max(best, value);
      alpha = std::max(alpha, value);
      if (alpha >= beta) break;
    }
    poolUsed = start;
    return best;
  }

  const std::vector<uint64_t>& earlierKeys;
  const std::function<bool()>& shouldStop;
  bool stopped = false;
  uint32_t nodes = 0;
  ChessMove killers[MAX_PLY][2];
  ChessPosition::MoveList scratch;  // used briefly, never across a call to search()
  std::array<Entry, POOL_SIZE> pool;
  int poolUsed = 0;
};
}  // namespace

ChessMove ChessEngine::findMove(const ChessPosition& position, const std::vector<uint64_t>& earlierKeys,
                                const Limits limits, const uint32_t seed, const std::function<bool()>& shouldStop) {
  return std::make_unique<Search>(earlierKeys, shouldStop)->findMove(position, limits, seed);
}

int ChessEngine::evaluate(const ChessPosition& position) {
  int officers = 0;  // the value of all pieces except pawns and kings
  int bishops[2] = {0, 0};
  int pawnsOnFile[2][SIZE] = {};
  int rearPawn[2][SIZE] = {};  // the rank of the rearmost pawn on a file, counted from the other side of the board
  for (int square = 0; square < SQUARES; ++square) {
    const ChessPiece piece = position.getPiece(square);
    if (piece == ChessPiece::None) continue;
    const int side = position.isWhite(square) ? 0 : 1;
    if (piece == ChessPiece::Pawn) {
      const int file = square % SIZE;
      const int rank = square / SIZE;
      pawnsOnFile[side][file]++;
      rearPawn[side][file] = std::max(rearPawn[side][file], side == 0 ? 7 - rank : rank);
    } else {
      officers += valueOf(piece);
      if (piece == ChessPiece::Bishop) bishops[side]++;
    }
  }
  const bool endgame = officers <= 2600;

  int total = 0;
  for (int square = 0; square < SQUARES; ++square) {
    const ChessPiece piece = position.getPiece(square);
    if (piece == ChessPiece::None) continue;
    const int side = position.isWhite(square) ? 0 : 1;
    const int file = square % SIZE;
    const int rank = side == 0 ? square / SIZE : 7 - square / SIZE;  // from the own side
    const int outside = distanceFromMiddle(square);
    int value = valueOf(piece);
    switch (piece) {
      case ChessPiece::Pawn: {
        value += endgame ? 6 * rank : 3 * rank;
        if ((file == 3 || file == 4) && rank >= 3) value += 20;
        if ((file == 2 || file == 5) && rank == 3) value += 8;
        if (pawnsOnFile[side][file] > 1) value -= 12;
        bool alone = true;
        bool passed = true;
        for (int near = std::max(0, file - 1); near <= std::min(SIZE - 1, file + 1); ++near) {
          if (near != file && pawnsOnFile[side][near] > 0) alone = false;
          // An enemy pawn ahead on this or the next file can stop or take it.
          if (pawnsOnFile[1 - side][near] > 0 && rearPawn[1 - side][near] > rank) passed = false;
        }
        if (alone) value -= 12;
        if (passed) value += (endgame ? 4 : 2) * rank * rank;
        break;
      }
      case ChessPiece::Knight:
        value += 24 - 14 * outside - (rank == 0 ? 10 : 0);
        break;
      case ChessPiece::Bishop:
        value += 12 - 6 * outside - (rank == 0 ? 12 : 0);
        break;
      case ChessPiece::Rook:
        if (rank == 6) value += 20;
        if (pawnsOnFile[side][file] == 0) value += pawnsOnFile[1 - side][file] == 0 ? 20 : 10;
        if (file == 3 || file == 4) value += 5;
        break;
      case ChessPiece::Queen:
        value += 4 - 3 * outside;
        break;
      case ChessPiece::King:
        if (endgame) {
          value += 30 - 12 * outside;
        } else {
          value -= 18 * rank;
          if (rank == 0 && (file <= 2 || file >= 6)) value += 30;
          // Pawns in front of the king keep it safe.
          for (int near = std::max(0, file - 1); near <= std::min(SIZE - 1, file + 1); ++near) {
            if (pawnsOnFile[side][near] == 0) value -= 12;
          }
        }
        break;
      case ChessPiece::None:
        break;
    }
    total += side == 0 ? value : -value;
  }
  if (bishops[0] > 1) total += 30;
  if (bishops[1] > 1) total -= 30;

  // With only a king left on one side, drive that king to the edge and bring the other one near it.
  if (endgame && officers >= 500) {
    const int kings[2] = {position.findKing(true), position.findKing(false)};
    const int distance =
        std::max(std::abs(kings[0] % SIZE - kings[1] % SIZE), std::abs(kings[0] / SIZE - kings[1] / SIZE));
    if (total > 400) total += 15 * distanceFromMiddle(kings[1]) - 5 * distance;
    if (total < -400) total -= 15 * distanceFromMiddle(kings[0]) - 5 * distance;
  }
  return position.isWhiteToMove() ? total : -total;
}
