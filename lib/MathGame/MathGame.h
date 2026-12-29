#pragma once

#include <array>
#include <cstdint>
#include <string>

// The rules, puzzles and score of the math puzzle: a square of nine numbers in which the three rows and the three
// columns are sums, with some of the numbers missing.
//
//   3 + 5 = 8       Cells are numbered 0 to 8, row by row. The third number of a row and of a column is the
//   +   +   +       result of the first two.
//   4 + 2 = 6
//   =   =   =
//   7 + 7 = 14
//
// Holds no pointers, so that a game can be copied for drawing while the player types on.
class MathGame {
 public:
  static constexpr int SIZE = 3;
  static constexpr int CELLS = SIZE * SIZE;
  static constexpr int LINES = 2 * SIZE;  // the rows, then the columns
  static constexpr int MAX_NUMBER = 99;

  enum class Level : uint8_t { Easy, Medium, Hard };
  static constexpr int LEVELS = 3;

  enum class Operation : char { Add = '+', Subtract = '-', Multiply = '*' };
  enum class Hint : uint8_t { None, Wrong, Line, Answer };

  using CellMask = uint16_t;  // one bit for each cell

  struct Puzzle {
    std::array<uint8_t, CELLS> solution{};
    std::array<Operation, LINES> operations{};
    CellMask given = 0;
    CellMask revealed = 0;                 // filled in by a hint
    CellMask wrong = 0;                    // found to be wrong by check() or a hint, and not changed since
    std::array<uint8_t, CELLS> entries{};  // what the player filled in; 0 is empty
  };

  struct Score {
    std::array<uint16_t, LEVELS> solved{};
    uint16_t solvedAlone = 0;  // without a number from a hint
  };

  // Starts with an empty score and an easy puzzle.
  explicit MathGame(uint32_t seed = 1);

  // Every level keeps its own puzzle, so nothing is lost by changing the level.
  Level getLevel() const { return level; }
  void setLevel(Level newLevel);
  // Makes a new puzzle of this level. Only possible when the current one is solved.
  void next();

  bool isSolved() const;
  // The number in this cell, or 0 if it is empty.
  int getNumber(int cell) const;
  Operation getOperation(int line) const { return puzzle().operations[line]; }
  bool isGiven(int cell) const { return has(puzzle().given, cell); }
  bool isWrong(int cell) const { return has(puzzle().wrong, cell); }
  // Whether the player can change this cell.
  bool isOpen(int cell) const { return !has(puzzle().given | puzzle().revealed, cell); }

  // The cell that is being filled in, or -1 when the puzzle is solved.
  int getSelected() const { return selected; }
  bool select(int cell);
  bool typeDigit(int digit);
  bool deleteDigit();

  // Marks the wrong numbers and returns how many there are. Empty cells do not count.
  int check();
  bool hasEmptyCell() const;

  // The first hint selects a number that is wrong, or else one that can be worked out now; getHintLine() then says from
  // which line, until that number is right. A second hint for the same cell fills it in.
  Hint giveHint();
  int getHintLine() const { return hintLine; }

  const Score& getScore() const { return score; }

  // The game as text to keep on the SD card.
  std::string save() const;
  // Leaves the game as it is and returns false if the text is damaged.
  bool load(const std::string& text);

  // The three cells of a line, the result last.
  static std::array<int, SIZE> getLineCells(int line);
  static int calculate(int left, Operation operation, int right);
  // Whether every line is right and all numbers can be worked out one after the other from those in the mask.
  static bool isValid(const Puzzle& puzzle);

 private:
  static bool has(const CellMask mask, const int cell) { return (mask >> cell) & 1; }
  static bool isRight(const Puzzle& puzzle);
  // A line that has this cell as its only number outside the mask, or -1.
  static int findLineFor(int cell, CellMask known);
  static bool canWorkOut(CellMask known);

  const Puzzle& puzzle() const { return puzzles[static_cast<int>(level)]; }
  Puzzle& puzzle() { return puzzles[static_cast<int>(level)]; }
  uint32_t random(uint32_t limit);
  void makePuzzle(Level forLevel);
  void selectFirstEmpty();
  void changed();  // after the number in the selected cell has changed

  uint32_t randomState;
  std::array<Puzzle, LEVELS> puzzles;
  Level level = Level::Easy;
  int8_t selected = -1;
  int8_t hintCell = -1;  // the cell that the last hint was about
  int8_t hintLine = -1;
  bool replaceOnType = false;  // the next digit starts the number again
  Score score;
};
