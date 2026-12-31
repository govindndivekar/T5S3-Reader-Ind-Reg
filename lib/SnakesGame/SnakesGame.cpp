#include "SnakesGame.h"

#include <sstream>

void SnakesGame::roll() {
  // SplitMix32: every seed gives a good sequence, also 0.
  randomState += 0x9E3779B9u;
  uint32_t value = randomState;
  value = (value ^ (value >> 16)) * 0x21F0AAADu;
  value = (value ^ (value >> 15)) * 0x735A2D97u;
  value ^= value >> 15;
  move(1 + static_cast<int>((static_cast<uint64_t>(value) * SIX) >> 32));
}

void SnakesGame::move(const int number) {
  if (isFinished()) return;
  Board& game = board();
  const uint8_t from = game.squares[game.current];
  uint8_t landed = from + number <= LAST_SQUARE ? from + number : from;
  uint8_t to = landed;
  for (const auto& jumps : {LADDERS, SNAKES}) {
    for (const Jump& jump : jumps) {
      if (jump.from == landed) to = jump.to;
    }
  }
  game.last = {game.current, static_cast<uint8_t>(number), from, landed, to};
  game.squares[game.current] = to;
  if (to != LAST_SQUARE && number != SIX) game.current = (game.current + 1) % getPlayerCount();
}

std::string SnakesGame::save() const {
  std::ostringstream text;
  text << "snakes1 " << static_cast<int>(mode) << "\n";
  for (const Board& game : boards) {
    for (const int square : game.squares) text << square << " ";
    text << static_cast<int>(game.current) << " " << static_cast<int>(game.last.player) << " "
         << static_cast<int>(game.last.number) << " " << static_cast<int>(game.last.from) << " "
         << static_cast<int>(game.last.landed) << " " << static_cast<int>(game.last.to) << "\n";
  }
  return text.str();
}

bool SnakesGame::load(const std::string& text) {
  std::istringstream input(text);
  std::string version;
  int savedMode = 0;
  if (!(input >> version >> savedMode) || version != "snakes1" || savedMode < 0 || savedMode >= MODES) return false;

  SnakesGame loaded = *this;
  const auto read = [&input](uint8_t& value, const int limit) {
    int number = 0;
    if (!(input >> number) || number < 0 || number > limit) return false;
    value = static_cast<uint8_t>(number);
    return true;
  };
  for (int i = 0; i < MODES; ++i) {
    loaded.mode = static_cast<Mode>(i);
    const int lastPlayer = loaded.getPlayerCount() - 1;
    Board& game = loaded.board();
    for (uint8_t& square : game.squares) {
      if (!read(square, LAST_SQUARE)) return false;
    }
    if (!read(game.current, lastPlayer) || !read(game.last.player, lastPlayer) || !read(game.last.number, SIX) ||
        !read(game.last.from, LAST_SQUARE) || !read(game.last.landed, LAST_SQUARE) ||
        !read(game.last.to, LAST_SQUARE)) {
      return false;
    }
  }
  loaded.mode = static_cast<Mode>(savedMode);
  *this = loaded;
  return true;
}
