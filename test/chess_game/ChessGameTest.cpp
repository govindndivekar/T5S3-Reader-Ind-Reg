#include <cctype>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <string>

#include "lib/ChessGame/ChessGame.h"

struct ChessTestAccess {
  static ChessPosition parse(const std::string& fen) {
    ChessPosition position;
    std::istringstream input(fen);
    std::string board, side, castling, enPassant;
    input >> board >> side >> castling >> enPassant;
    position.board.fill(0);
    int file = 0;
    int rank = 7;
    for (const char c : board) {
      if (c == '/') {
        rank--;
        file = 0;
      } else if (std::isdigit(static_cast<unsigned char>(c))) {
        file += c - '0';
      } else {
        const int piece = static_cast<int>(std::string(" pnbrqk").find(static_cast<char>(std::tolower(c))));
        position.board[rank * 8 + file++] = static_cast<int8_t>(std::isupper(c) ? piece : -piece);
      }
    }
    position.whiteToMove = side == "w";
    position.castling = 0;
    for (const char c : castling) {
      if (c != '-') position.castling |= 1 << std::string("KQkq").find(c);
    }
    position.enPassant = enPassant == "-" ? -1 : static_cast<int8_t>((enPassant[1] - '1') * 8 + enPassant[0] - 'a');
    return position;
  }
};

namespace {
int failures = 0;

#define CHECK(condition)                                       \
  do {                                                         \
    if (!(condition)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
      failures++;                                              \
    }                                                          \
  } while (0)

using State = ChessGame::State;
using Level = ChessGame::Level;

long countPositions(const ChessPosition& position, const int depth) {
  if (depth == 0) return 1;
  ChessPosition::MoveList list;
  position.listMoves(list);
  long count = 0;
  for (const ChessMove& move : list) {
    ChessPosition next = position;
    if (next.play(move)) count += countPositions(next, depth - 1);
  }
  return count;
}

// The well-known numbers of positions after so many moves, which check all rules of movement.
void testMoves() {
  const struct {
    const char* fen;
    int depth;
    long count;
  } cases[] = {
      {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", 4, 197281},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -", 3, 97862},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 5, 674624},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -", 4, 422333},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 3, 62379},
  };
  for (const auto& test : cases) {
    const ChessPosition position = ChessTestAccess::parse(test.fen);
    const long count = countPositions(position, test.depth);
    if (count != test.count) std::printf("%s: %ld instead of %ld\n", test.fen, count, test.count);
    CHECK(count == test.count);
  }
  CHECK(ChessTestAccess::parse(cases[0].fen).getKey() == ChessPosition().getKey());
}

ChessGame play(const std::string& moves, const Level level = Level::TwoPlayers) {
  ChessGame game;
  CHECK(game.load("chess1 " + std::to_string(static_cast<int>(level)) + " white " + moves));
  return game;
}

void testEndings() {
  CHECK(play("f2f3 e7e5 g2g4 d8h4").getState() == State::Checkmate);
  CHECK(play("g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1").getState() == State::Playing);
  CHECK(play("g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8").getState() == State::Repetition);
  // The shortest known stalemate.
  CHECK(play("e2e3 a7a5 d1h5 a8a6 h5a5 h7h5 h2h4 a6h6 a5c7 f7f6 c7d7 e8f7 d7b7 d8d3 b7b8 d3h7 b8c8 f7g6 c8e6")
            .getState() == State::Stalemate);
  CHECK(ChessTestAccess::parse("8/8/4k3/8/8/3NK3/8/8 w - -").isDeadDraw());
  CHECK(!ChessTestAccess::parse("8/8/4k3/8/8/3RK3/8/8 w - -").isDeadDraw());
  CHECK(!ChessTestAccess::parse("8/8/4k3/8/8/3PK3/8/8 w - -").isDeadDraw());
}

void testGame() {
  ChessGame game = play("e2e4 e7e5 g1f3", Level::Easy);
  CHECK(game.isReaderTurn());
  CHECK(!game.play({0, 24}));
  CHECK(game.undo() && game.getMoveCount() == 2 && !game.isReaderTurn());  // only the player's own move
  CHECK(game.undo() && game.getMoveCount() == 0);
  CHECK(!game.canUndo() && !game.undo());

  game = play("e2e4 e7e5 g1f3");
  CHECK(game.undo() && game.getMoveCount() == 2);
  CHECK(game.play({6, 21}));

  CHECK(play("e2e4 d7d5 e4d5").wasCapture() && !play("e2e4 d7d5").wasCapture());

  ChessGame copy;
  CHECK(copy.load(game.save()));
  CHECK(copy.save() == game.save() && copy.getPosition().getKey() == game.getPosition().getKey());

  ChessGame black;
  black.start(false);
  CHECK(black.isReaderTurn());
  CHECK(black.play({12, 28}));
  CHECK(!black.isReaderTurn() && !black.canUndo());

  const std::string before = copy.save();
  for (const char* damaged : {"", "chess2 0 white", "chess1 4 white", "chess1 0 green", "chess1 0 white e2e5",
                              "chess1 0 white e2", "chess1 0 white e2e4x", "chess1 0 white z9e4"}) {
    CHECK(!copy.load(damaged));
  }
  CHECK(copy.save() == before);
}

std::string best(const std::string& fen, const int depth) {
  return ChessGame::toText(ChessEngine::findMove(ChessTestAccess::parse(fen), {}, {depth, 0}, 1, [] { return false; }));
}

void testEngine() {
  CHECK(ChessEngine::evaluate(ChessPosition()) == 0);
  CHECK(best("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - -", 2) == "d1d8");         // mate in one
  CHECK(best("6k1/5ppp/8/8/8/8/5PPP/3r2K1 w - -", 2).empty() == false);  // in mate: no crash
  CHECK(best("kbK5/pp6/1P6/8/8/8/8/R7 w - -", 4) == "a1a6");             // mate in two
  CHECK(best("4k3/8/8/3q4/4P3/8/8/4K3 w - -", 1) == "e4d5");             // takes the queen
  CHECK(best("4k3/8/2p5/3p4/8/8/8/3QK3 w - -", 1) != "d1d5");            // sees the recapture
  CHECK(best("8/P7/8/8/8/k7/8/K7 w - -", 3) == "a7a8q");
  // When asked to stop at once, there still is a legal move.
  const ChessMove hurried = ChessEngine::findMove(ChessPosition(), {}, {8, 0}, 1, [] { return true; });
  CHECK(ChessPosition().isLegal(hurried));
}

// Plays the levels against each other. Every move has to be legal, and the higher level should win.
void testLevels() {
  int nodesLeft = 0;
  int points[2] = {0, 0};
  constexpr int GAMES = 12;
  for (int number = 0; number < GAMES; ++number) {
    ChessGame game;
    const bool strongIsWhite = number % 2 == 0;
    uint32_t seed = 77 * number + 5;
    while (game.getState() == State::Playing && game.getMoveCount() < 240) {
      const bool strong = game.getPosition().isWhiteToMove() == strongIsWhite;
      game.setLevel(strong ? Level::Medium : Level::Easy);
      nodesLeft = 400;  // calls, each after 256 positions
      const ChessMove move = ChessEngine::findMove(game.getPosition(), game.getKeys(), game.getLimits(), seed++,
                                                   [&nodesLeft] { return --nodesLeft <= 0; });
      if (!game.play(move)) {
        CHECK(!"legal move");
        return;
      }
    }
    if (game.getState() == State::Checkmate) {
      points[(game.getPosition().isWhiteToMove() != strongIsWhite) ? 0 : 1]++;
    }
  }
  std::printf("Medium won %d and Easy won %d of %d games\n", points[0], points[1], GAMES);
  CHECK(points[0] > 2 * points[1]);
}
}  // namespace

int main() {
  testMoves();
  testEndings();
  testGame();
  testEngine();
  testLevels();
  std::printf(failures == 0 ? "All chess tests passed\n" : "%d chess tests failed\n", failures);
  return failures == 0 ? 0 : 1;
}
