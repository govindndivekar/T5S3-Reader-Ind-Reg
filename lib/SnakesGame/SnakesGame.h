#pragma once

#include <array>
#include <cstdint>
#include <string>

// The rules of Snakes and Ladders on a board of 100 squares, for one player against the reader or for two to four
// people who share the device. A six gives another turn, and square 100 has to be reached exactly.
//
// Holds no pointers, so that a game can be copied for drawing.
class SnakesGame {
 public:
  static constexpr int LAST_SQUARE = 100;
  static constexpr int MAX_PLAYERS = 4;
  static constexpr int SIX = 6;

  // Every mode keeps its own game, so nothing is lost by changing the mode.
  enum class Mode : uint8_t { Reader, TwoPlayers, ThreePlayers, FourPlayers };
  static constexpr int MODES = 4;
  static constexpr int READER = 1;  // the reader's player number in Mode::Reader

  struct Jump {
    uint8_t from;
    uint8_t to;
  };
  static constexpr std::array<Jump, 7> LADDERS{{{4, 26}, {7, 34}, {19, 41}, {28, 55}, {43, 64}, {62, 81}, {70, 92}}};
  static constexpr std::array<Jump, 7> SNAKES{{{98, 79}, {95, 56}, {88, 67}, {74, 47}, {52, 11}, {46, 25}, {37, 17}}};

  struct Roll {
    uint8_t player = 0;
    uint8_t number = 0;  // 0 before the first roll of a game
    uint8_t from = 0;
    uint8_t landed = 0;  // before a snake or a ladder; the same as from if the player could not move
    uint8_t to = 0;
  };

  explicit SnakesGame(uint32_t seed = 1) : randomState(seed) {}

  Mode getMode() const { return mode; }
  void setMode(Mode newMode) { mode = newMode; }
  int getPlayerCount() const { return mode == Mode::Reader ? 2 : static_cast<int>(mode) + 1; }

  // The square of a player; 0 is in front of the board.
  int getSquare(int player) const { return board().squares[player]; }
  int getCurrentPlayer() const { return board().current; }
  bool isReaderTurn() const { return mode == Mode::Reader && board().current == READER && !isFinished(); }
  // After the last roll, the winner stays the current player.
  bool isFinished() const { return board().squares[board().current] == LAST_SQUARE; }
  const Roll& getLastRoll() const { return board().last; }

  // Rolls the die for the current player and moves them. Does nothing when the game is finished.
  void roll();
  void move(int number);
  void restart() { board() = Board{}; }

  // The game as text to keep on the SD card.
  std::string save() const;
  // Leaves the game as it is and returns false if the text is damaged.
  bool load(const std::string& text);

 private:
  struct Board {
    std::array<uint8_t, MAX_PLAYERS> squares{};
    uint8_t current = 0;
    Roll last;
  };
  const Board& board() const { return boards[static_cast<int>(mode)]; }
  Board& board() { return boards[static_cast<int>(mode)]; }

  uint32_t randomState;
  std::array<Board, MODES> boards;
  Mode mode = Mode::Reader;
};
