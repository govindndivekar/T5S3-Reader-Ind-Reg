#include "lib/MathGame/MathGame.h"

#include <cstdio>
#include <set>
#include <sstream>
#include <string>

namespace {
int failures = 0;

#define CHECK(condition)                                       \
  do {                                                         \
    if (!(condition)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
      failures++;                                              \
    }                                                          \
  } while (0)

using Level = MathGame::Level;
using Hint = MathGame::Hint;

//  3 + 5 =  8
//  4 + 2 =  6      The numbers 5, 2 and 14 are missing: cells 1, 4 and 8.
//  7 + 7 = 14
const std::string EASY = "++++++ 3 5 8 4 2 6 7 7 14 237 0 0 0 0 0 0 0 0 0 0\n";
const std::string SAVED = "mathgame1 0 0 0 0 0\n" + EASY + EASY + EASY;

MathGame knownGame() {
  MathGame game;
  CHECK(game.load(SAVED));
  return game;
}

void type(MathGame& game, const int number) {
  if (number > 9) game.typeDigit(number / 10);
  game.typeDigit(number % 10);
}

int countEmpty(const MathGame& game) {
  int empty = 0;
  for (int cell = 0; cell < MathGame::CELLS; ++cell) empty += game.getNumber(cell) == 0;
  return empty;
}

// The number that makes the hinted line right, worked out by trying them all as a player could.
int workOut(const MathGame& game, const int line) {
  int found = 0;
  int answers = 0;
  for (int number = 1; number <= MathGame::MAX_NUMBER; ++number) {
    int values[3];
    int i = 0;
    for (const int cell : MathGame::getLineCells(line)) {
      values[i++] = cell == game.getSelected() ? number : game.getNumber(cell);
    }
    if (MathGame::calculate(values[0], game.getOperation(line), values[1]) == values[2]) {
      found = number;
      answers++;
    }
  }
  CHECK(answers == 1);
  return found;
}

void testPuzzles() {
  const int maxNumbers[] = {20, 50, 99};
  const int emptyCells[] = {3, 4, 5};
  for (int level = 0; level < MathGame::LEVELS; ++level) {
    std::set<std::string> different;
    std::set<char> operations;
    MathGame game(1234);
    game.setLevel(static_cast<Level>(level));
    constexpr int COUNT = 2000;
    for (int i = 0; i < COUNT; ++i) {
      CHECK(countEmpty(game) == emptyCells[level]);
      std::string key;
      for (int cell = 0; cell < MathGame::CELLS; ++cell) key += std::to_string(game.getNumber(cell)) + " ";
      different.insert(key);
      // Every puzzle can be solved from the lines that the hints point at, without guessing.
      while (!game.isSolved()) {
        CHECK(game.giveHint() == Hint::Line);
        const int answer = workOut(game, game.getHintLine());
        CHECK(answer <= maxNumbers[level]);
        operations.insert(static_cast<char>(game.getOperation(game.getHintLine())));
        const int before = countEmpty(game);
        type(game, answer);
        CHECK(countEmpty(game) == before - 1);
        if (countEmpty(game) == before) return;
      }
      game.next();
    }
    CHECK(game.getScore().solved[level] == COUNT);
    CHECK(game.getScore().solvedAlone == COUNT);
    CHECK(different.size() > COUNT * 3 / 4);
    CHECK(operations.size() == (level == 2 ? 3u : 2u));
  }
}

void testTyping() {
  MathGame game = knownGame();
  CHECK(game.getSelected() == 1);
  CHECK(!game.select(0));  // a given number
  CHECK(!game.typeDigit(0));
  CHECK(game.typeDigit(1) && game.typeDigit(0) && game.getNumber(1) == 10);
  CHECK(game.typeDigit(7) && game.getNumber(1) == 7);
  CHECK(game.typeDigit(3) && game.getNumber(1) == 73);
  CHECK(game.deleteDigit() && game.getNumber(1) == 7);
  CHECK(game.deleteDigit() && !game.deleteDigit() && game.getNumber(1) == 0);
  // A number that was filled in earlier is replaced, not continued.
  type(game, 6);
  CHECK(game.select(4) && game.select(1));
  type(game, 5);
  CHECK(game.getNumber(1) == 5);
}

void testCheckAndScore() {
  MathGame game = knownGame();
  CHECK(game.check() == 0 && game.hasEmptyCell());
  type(game, 6);
  game.select(4);
  type(game, 2);
  CHECK(game.check() == 1 && game.isWrong(1) && !game.isWrong(4) && !game.isWrong(8));
  game.select(1);
  type(game, 5);
  CHECK(!game.isWrong(1));
  game.next();  // not solved yet, so nothing happens
  CHECK(game.getNumber(1) == 5);
  game.select(8);
  type(game, 14);
  CHECK(game.isSolved() && game.getSelected() == -1 && !game.typeDigit(1) && !game.select(1));
  CHECK(game.giveHint() == Hint::None);
  CHECK(game.getScore().solved[0] == 1 && game.getScore().solvedAlone == 1);
  game.next();
  CHECK(!game.isSolved() && countEmpty(game) == 3 && game.getSelected() >= 0);
}

void testHints() {
  MathGame game = knownGame();
  CHECK(game.giveHint() == Hint::Line && game.getSelected() == 1 && game.getHintLine() == 0);
  CHECK(game.giveHint() == Hint::Answer && game.getNumber(1) == 5 && !game.isOpen(1) && !game.isGiven(1));
  CHECK(game.getSelected() == 4 && game.getHintLine() == -1);
  // Choosing another cell starts again with a clue for that one.
  CHECK(game.giveHint() == Hint::Line && game.getSelected() == 4);
  CHECK(game.select(8) && game.getHintLine() == -1);
  CHECK(game.giveHint() == Hint::Line && game.getSelected() == 8);
  // The clue stays while the number is typed. Once it is right, the next hint is about another cell.
  CHECK(game.typeDigit(1) && game.getHintLine() >= 0);
  CHECK(game.typeDigit(4) && game.getHintLine() == -1);
  CHECK(game.giveHint() == Hint::Line && game.getSelected() == 4 && game.isOpen(8));
  game.select(8);
  while (game.deleteDigit()) {
  }
  // A wrong number comes before anything else.
  game.select(4);
  type(game, 9);
  game.select(8);
  CHECK(game.giveHint() == Hint::Wrong && game.getSelected() == 4 && game.isWrong(4));
  CHECK(game.giveHint() == Hint::Answer && game.getNumber(4) == 2 && !game.isWrong(4));
  type(game, 14);
  CHECK(game.isSolved() && game.getScore().solved[0] == 1 && game.getScore().solvedAlone == 0);
}

void testLevelsAndSaving() {
  MathGame game(99);
  type(game, 7);
  const int cell = game.getSelected();
  game.setLevel(Level::Hard);
  CHECK(countEmpty(game) == 5);
  game.giveHint();
  game.giveHint();
  CHECK(countEmpty(game) == 4);

  MathGame loaded(5);
  CHECK(loaded.load(game.save()) && loaded.save() == game.save());
  CHECK(loaded.getLevel() == Level::Hard && countEmpty(loaded) == 4);
  loaded.setLevel(Level::Easy);
  CHECK(loaded.getNumber(cell) == game.getNumber(cell) || loaded.getNumber(cell) == 7);

  const std::string before = game.save();
  for (size_t length = 0; length + 2 < before.size(); ++length) {
    // The last number may lose a digit and still be a number.
    if (length > before.rfind(' ')) break;
    CHECK(!game.load(before.substr(0, length)));
  }
  std::string damaged = SAVED;
  damaged.replace(damaged.find(" 14 "), 4, " 15 ");  // a sum that is not right
  CHECK(!game.load(damaged));
  damaged = SAVED;
  damaged.replace(damaged.find(" 237 "), 5, " 7 ");  // too few numbers to solve it
  CHECK(!game.load(damaged));
  CHECK(!game.load("mathgame1 3" + SAVED.substr(11)));
  CHECK(!game.load("wordgame1 0 0 0 0"));
  CHECK(game.save() == before);
}
}  // namespace

int main() {
  testPuzzles();
  testTyping();
  testCheckAndScore();
  testHints();
  testLevelsAndSaving();
  if (failures == 0) std::printf("All math game tests passed\n");
  return failures == 0 ? 0 : 1;
}
