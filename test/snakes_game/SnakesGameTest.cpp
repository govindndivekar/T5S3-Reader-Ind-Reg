#include <array>
#include <cstdio>
#include <set>
#include <string>

#include "lib/SnakesGame/SnakesGame.h"

namespace {
int failures = 0;

#define CHECK(condition)                                       \
  do {                                                         \
    if (!(condition)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
      failures++;                                              \
    }                                                          \
  } while (0)

using Mode = SnakesGame::Mode;

void testBoard() {
  std::set<int> ends;
  for (const auto& ladder : SnakesGame::LADDERS) {
    CHECK(ladder.from < ladder.to && ladder.to < SnakesGame::LAST_SQUARE);
    ends.insert({ladder.from, ladder.to});
  }
  for (const auto& snake : SnakesGame::SNAKES) {
    CHECK(snake.from > snake.to && snake.to > 0);
    ends.insert({snake.from, snake.to});
  }
  CHECK(ends.size() == 2 * (SnakesGame::LADDERS.size() + SnakesGame::SNAKES.size()));  // no square has two
}

void testRules() {
  SnakesGame game;
  game.move(4);  // up the ladder from 4 to 26
  CHECK(game.getSquare(0) == 26 && game.getLastRoll().landed == 4 && game.isReaderTurn());
  game.move(6);
  CHECK(game.getSquare(1) == 6 && game.isReaderTurn());  // a six gives another turn
  game.move(5);
  CHECK(game.getSquare(1) == 11 && !game.isReaderTurn());

  CHECK(
      game.load("snakes1 1\n0 0 0 0 0 0 0 0 0 0\n97 40 0 0 0 1 1 40 40 40\n"
                "0 0 0 0 0 0 0 0 0 0\n0 0 0 0 0 0 0 0 0 0\n"));
  game.move(4);  // too far
  CHECK(game.getSquare(0) == 97 && game.getCurrentPlayer() == 1);
  game.move(6);  // 46 has a snake, down to 25
  CHECK(game.getSquare(1) == 25 && game.getCurrentPlayer() == 1);
  game.move(1);
  game.move(3);
  CHECK(game.isFinished() && game.getCurrentPlayer() == 0);
  game.roll();
  CHECK(game.isFinished() && game.getSquare(1) == 26);

  SnakesGame copy;
  CHECK(copy.load(game.save()) && copy.save() == game.save() && copy.getMode() == Mode::TwoPlayers);
  copy.restart();
  CHECK(!copy.isFinished() && copy.getSquare(0) == 0 && copy.getLastRoll().number == 0);
  CHECK(!copy.load("") && !copy.load("snakes1 4") && !copy.load("snakes1 0\n101 0 0 0 0 0 0 0 0 0"));
  CHECK(!copy.load("snakes1 0\n0 0 0 0 2 0 0 0 0 0"));  // there is no third player in this mode
}

void testDie() {
  SnakesGame game(0);
  std::array<int, 7> counts{};
  int games = 0;
  for (int i = 0; i < 60000; ++i) {
    game.setMode(static_cast<Mode>(games % SnakesGame::MODES));
    game.roll();
    counts[game.getLastRoll().number]++;
    if (game.isFinished()) {
      game.restart();
      games++;
    }
  }
  CHECK(games > 200);
  for (int number = 1; number <= 6; ++number) CHECK(counts[number] > 9500 && counts[number] < 10500);
  std::printf("%d games, %d rolls each\n", games, 60000 / games);
}
}  // namespace

int main() {
  testBoard();
  testRules();
  testDie();
  std::printf(failures == 0 ? "All Snakes and Ladders tests passed\n" : "%d Snakes and Ladders tests failed\n",
              failures);
  return failures == 0 ? 0 : 1;
}
