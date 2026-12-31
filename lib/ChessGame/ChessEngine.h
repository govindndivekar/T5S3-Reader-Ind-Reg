#pragma once

#include <functional>
#include <vector>

#include "ChessPosition.h"

// Finds a move for the reader. Needs about 25 KB of heap while it runs, and little stack.
class ChessEngine {
 public:
  struct Limits {
    int depth = 1;         // moves to look ahead, of both sides together; captures are always followed to the end
    int carelessness = 0;  // how much worse than the best a chosen move may be, in hundredths of a pawn
  };

  // Moves already played lead to these positions; the engine avoids repeating them when it is ahead.
  // shouldStop is called often. When it returns true, the best move found so far is returned.
  // Returns an invalid move only if there is no legal one.
  static ChessMove findMove(const ChessPosition& position, const std::vector<uint64_t>& earlierKeys, Limits limits,
                            uint32_t seed, const std::function<bool()>& shouldStop);

  // The value of a position for the side to move, in hundredths of a pawn.
  static int evaluate(const ChessPosition& position);
};
