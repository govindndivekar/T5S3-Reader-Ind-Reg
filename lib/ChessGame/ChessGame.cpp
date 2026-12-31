#include "ChessGame.h"

#include <algorithm>
#include <sstream>

namespace {
constexpr const char* PIECE_LETTERS = " pnbrqk";

bool parseSquare(const char file, const char rank, uint8_t& square) {
  if (file < 'a' || file > 'h' || rank < '1' || rank > '8') return false;
  square = static_cast<uint8_t>((rank - '1') * ChessPosition::SIZE + file - 'a');
  return true;
}

bool parseMove(const std::string& text, ChessMove& move) {
  if (text.size() != 4 && text.size() != 5) return false;
  if (!parseSquare(text[0], text[1], move.from) || !parseSquare(text[2], text[3], move.to)) return false;
  move.promotion = ChessPiece::None;
  if (text.size() == 5) {
    const size_t piece = std::string(PIECE_LETTERS).find(text[4]);
    if (piece == std::string::npos || piece == 0) return false;
    move.promotion = static_cast<ChessPiece>(piece);
  }
  return true;
}
}  // namespace

void ChessGame::start(const bool asWhite) {
  playerWhite = asWhite;
  replay(0);
}

bool ChessGame::play(const ChessMove& move) {
  if (state != State::Playing || !position.isLegal(move)) return false;
  keys.push_back(position.getKey());
  moves.push_back(move);
  lastWasCapture = position.isCapture(move);
  position.play(move);
  updateState();
  return true;
}

void ChessGame::updateState() {
  state = State::Playing;
  if (!position.hasLegalMove()) {
    state = position.isInCheck() ? State::Checkmate : State::Stalemate;
  } else if (position.isDeadDraw()) {
    state = State::TooFewPieces;
  } else if (position.getQuietMoves() >= 100) {
    state = State::FiftyMoves;
  } else if (std::count(keys.begin(), keys.end(), position.getKey()) >= 2) {
    state = State::Repetition;
  }
}

int ChessGame::getMovesToUndo() const {
  if (level == Level::TwoPlayers) return 1;
  // After an even number of moves it is White's turn.
  const bool playersTurn = (moves.size() % 2 == 0) == playerWhite;
  return playersTurn ? 2 : 1;
}

bool ChessGame::canUndo() const { return static_cast<int>(moves.size()) >= getMovesToUndo(); }

bool ChessGame::undo() {
  if (!canUndo()) return false;
  replay(moves.size() - getMovesToUndo());
  return true;
}

void ChessGame::replay(const size_t count) {
  moves.resize(count);
  keys.clear();
  position = ChessPosition();
  lastWasCapture = false;
  for (const ChessMove& move : moves) {
    keys.push_back(position.getKey());
    lastWasCapture = position.isCapture(move);
    position.play(move);
  }
  updateState();
}

ChessEngine::Limits ChessGame::getLimits() const {
  switch (level) {
    case Level::Easy:
      return {1, 120};
    case Level::Medium:
      return {2, 30};
    default:
      return {8, moves.size() < 8 ? 15 : 0};
  }
}

std::string ChessGame::toText(const ChessMove& move) {
  std::string text;
  for (const int square : {move.from, move.to}) {
    text += static_cast<char>('a' + square % ChessPosition::SIZE);
    text += static_cast<char>('1' + square / ChessPosition::SIZE);
  }
  if (move.promotion != ChessPiece::None) text += PIECE_LETTERS[static_cast<int>(move.promotion)];
  return text;
}

std::string ChessGame::save() const {
  std::ostringstream text;
  text << "chess1 " << static_cast<int>(level) << " " << (playerWhite ? "white" : "black") << "\n";
  for (const ChessMove& move : moves) text << toText(move) << "\n";
  return text.str();
}

bool ChessGame::load(const std::string& text) {
  std::istringstream input(text);
  std::string version;
  std::string side;
  int savedLevel = 0;
  if (!(input >> version >> savedLevel >> side) || version != "chess1" || savedLevel < 0 || savedLevel >= LEVELS ||
      (side != "white" && side != "black")) {
    return false;
  }
  ChessGame loaded;
  loaded.level = static_cast<Level>(savedLevel);
  loaded.playerWhite = side == "white";
  std::string word;
  while (input >> word) {
    ChessMove move;
    if (!parseMove(word, move) || !loaded.play(move)) return false;
  }
  *this = loaded;
  return true;
}
