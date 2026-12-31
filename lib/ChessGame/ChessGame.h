#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ChessEngine.h"
#include "ChessPosition.h"

// A game of chess with its history, against the reader or between two people who share the device.
class ChessGame {
 public:
  enum class Level : uint8_t { Easy, Medium, Hard, TwoPlayers };
  static constexpr int LEVELS = 4;

  enum class State : uint8_t { Playing, Checkmate, Stalemate, Repetition, FiftyMoves, TooFewPieces };

  Level getLevel() const { return level; }
  // The game goes on with the other opponent.
  void setLevel(const Level newLevel) { level = newLevel; }
  bool isPlayerWhite() const { return playerWhite; }

  const ChessPosition& getPosition() const { return position; }
  State getState() const { return state; }
  bool isReaderTurn() const {
    return level != Level::TwoPlayers && state == State::Playing && position.isWhiteToMove() != playerWhite;
  }
  int getMoveCount() const { return static_cast<int>(moves.size()); }
  ChessMove getLastMove() const { return moves.empty() ? ChessMove{} : moves.back(); }
  bool wasCapture() const { return lastWasCapture; }  // the last move
  // The positions before the current one, for ChessEngine.
  const std::vector<uint64_t>& getKeys() const { return keys; }

  void start(bool asWhite);
  bool play(const ChessMove& move);
  // Takes back the last move of the player and the reader's answer to it. In a game of two people, takes back one move.
  bool undo();
  bool canUndo() const;

  // How the reader plays at this level.
  ChessEngine::Limits getLimits() const;
  static ChessEngine::Limits getHintLimits() { return {8, 0}; }

  // The game as text to keep on the SD card.
  std::string save() const;
  // Leaves the game as it is and returns false if the text is damaged.
  bool load(const std::string& text);

  static std::string toText(const ChessMove& move);  // such as "e2e4" or "e7e8q"

 private:
  void replay(size_t count);
  void updateState();
  int getMovesToUndo() const;

  Level level = Level::Easy;
  bool playerWhite = true;
  ChessPosition position;
  State state = State::Playing;
  bool lastWasCapture = false;
  std::vector<ChessMove> moves;
  std::vector<uint64_t> keys;  // of the position before each move
};
