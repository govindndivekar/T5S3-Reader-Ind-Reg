#include "ChessActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <vector>

#include "GameDrawing.h"
#include "GamesActivity.h"
#include "MappedInputManager.h"
#include "components/icons/chesspieces.h"
#include "fontIds.h"

using GameDrawing::BUTTON_HEIGHT;
using GameDrawing::contains;
using GameDrawing::drawButton;
using GameDrawing::format;
using GameDrawing::getPart;

namespace {
constexpr const char* SAVE_FILE = "/.crosspoint/chess.txt";

constexpr int SQUARE_SIZE = 64;
constexpr int LEVELS_HEIGHT = 48;
constexpr int MESSAGE_LINES = 2;
constexpr int PANEL_HEIGHT = 72;
constexpr int SELECTED_BORDER = 6;
constexpr int LAST_MOVE_BORDER = 2;
constexpr int TARGET_RADIUS = 8;
constexpr unsigned long MOVE_TIME_MS = 8000;
constexpr unsigned long HINT_TIME_MS = 4000;
constexpr uint32_t JOB_STACK_BYTES = 12288;
// Updating only what changed leaves faint traces, so the whole screen is drawn again after this many times.
constexpr int MAX_PARTIAL_UPDATES = 20;

constexpr StrId LEVEL_NAMES[ChessGame::LEVELS] = {StrId::STR_CHESS_EASY, StrId::STR_CHESS_MEDIUM, StrId::STR_CHESS_HARD,
                                                  StrId::STR_CHESS_TWO_PLAYERS};
constexpr StrId PIECE_NAMES[] = {StrId::STR_CHESS_PAWN, StrId::STR_CHESS_KNIGHT, StrId::STR_CHESS_BISHOP,
                                 StrId::STR_CHESS_ROOK, StrId::STR_CHESS_QUEEN,  StrId::STR_CHESS_KING};
constexpr ChessPiece PROMOTIONS[] = {ChessPiece::Queen, ChessPiece::Rook, ChessPiece::Bishop, ChessPiece::Knight};

const char* getPieceName(const ChessPiece piece) { return I18N.get(PIECE_NAMES[static_cast<int>(piece) - 1]); }

std::string getSquareName(const int square) {
  return {static_cast<char>('a' + square % ChessPosition::SIZE), static_cast<char>('1' + square / ChessPosition::SIZE)};
}

const char* getColorName(const bool white) { return white ? tr(STR_CHESS_WHITE) : tr(STR_CHESS_BLACK); }
}  // namespace

// The task only touches this, never the activity, so the activity can be closed while the task still runs.
struct ChessActivity::Job {
  ChessPosition position;
  std::vector<uint64_t> keys;
  ChessEngine::Limits limits;
  unsigned long timeMs = 0;
  uint32_t seed = 0;
  Thinking purpose = Thinking::Move;
  ChessMove result;
  std::atomic<bool> cancelled{false};
  std::atomic<bool> done{false};

  static bool start(const std::shared_ptr<Job>& job) {
    auto* taskJob = new std::shared_ptr<Job>(job);
    // On the core of the main loop: the other one has a watchdog, which a long search would set off.
    if (xTaskCreatePinnedToCore(&Job::taskMain, "Chess", JOB_STACK_BYTES, taskJob, 1, nullptr, ARDUINO_RUNNING_CORE) ==
        pdPASS) {
      return true;
    }
    delete taskJob;
    return false;
  }

 private:
  static void taskMain(void* param) {
    {
      // vTaskDelete() does not return, so everything the task owns must be released before it.
      const std::unique_ptr<std::shared_ptr<Job>> owner(static_cast<std::shared_ptr<Job>*>(param));
      (*owner)->run();
    }
    vTaskDelete(nullptr);
  }

  void run() {
    const unsigned long startedAt = millis();
    result = ChessEngine::findMove(position, keys, limits, seed,
                                   [this, startedAt] { return cancelled || millis() - startedAt >= timeMs; });
    done = true;
  }
};

void ChessActivity::onEnter() {
  Activity::onEnter();
  const String saved = Storage.exists(SAVE_FILE) ? Storage.readFile(SAVE_FILE) : String();
  if (!game.load(saved.c_str())) {
    if (!saved.isEmpty()) LOG_ERR("GAME", "The saved chess game is damaged; starting over");
    view.help = true;
  }
  showGame();
}

void ChessActivity::onExit() {
  stopThinking();
  saveGame();
  Activity::onExit();
}

void ChessActivity::saveGame() const {
  Storage.mkdir("/.crosspoint");
  if (!Storage.writeFile(SAVE_FILE, game.save().c_str())) LOG_ERR("GAME", "Could not save the chess game");
}

void ChessActivity::show(const View& next) {
  taskENTER_CRITICAL(&viewMutex);
  view = next;
  taskEXIT_CRITICAL(&viewMutex);
  requestUpdate();
}

void ChessActivity::showGame() {
  View next;
  next.position = game.getPosition();
  next.level = game.getLevel();
  next.state = game.getState();
  next.lastMove = game.getLastMove();
  next.lastWasCapture = game.wasCapture();
  next.playerWhite = game.isPlayerWhite();
  next.canUndo = game.canUndo();
  next.thinking = game.isReaderTurn() ? Thinking::Move : Thinking::No;
  next.help = view.help;
  show(next);
}

void ChessActivity::toggleHelp() {
  View next = view;
  next.help = !view.help;
  show(next);
}

void ChessActivity::think(const Thinking purpose) {
  const bool hint = purpose == Thinking::Hint;
  auto next = std::make_shared<Job>();
  next->position = game.getPosition();
  next->keys = game.getKeys();
  next->limits = hint ? ChessGame::getHintLimits() : game.getLimits();
  next->timeMs = hint ? HINT_TIME_MS : MOVE_TIME_MS;
  next->seed = esp_random();
  next->purpose = purpose;
  if (Job::start(next)) {
    job = next;
  } else {
    LOG_ERR("GAME", "No memory for the chess task");
  }
}

void ChessActivity::stopThinking() {
  if (job) job->cancelled = true;
  job.reset();
}

void ChessActivity::playMove(const ChessMove& move) {
  if (!game.play(move)) return;
  showGame();
  saveGame();
}

void ChessActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view.help) {
      toggleHelp();
    } else {
      activityManager.goToGames(GamesActivity::CHESS);
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    toggleHelp();
    return;
  }
  const bool playersTurn = game.getState() == ChessGame::State::Playing && !game.isReaderTurn();
  if (mappedInput.wasReleased(MappedInputManager::Button::Left) && !view.help && playersTurn && !job) {
    think(Thinking::Hint);
    if (job) {
      showGame();
      View next = view;
      next.thinking = Thinking::Hint;
      show(next);
    }
    return;
  }

  if (!job) {
    if (game.isReaderTurn() && !view.help) think(Thinking::Move);
  } else if (job->done) {
    const std::shared_ptr<Job> finished = std::move(job);
    job = nullptr;
    if (finished->purpose == Thinking::Move) {
      // A question about a new game stays open.
      const bool asking = view.panel == Panel::NewGame;
      playMove(finished->result);
      if (asking) {
        View next = view;
        next.panel = Panel::NewGame;
        show(next);
      }
    } else {
      View next = view;
      next.thinking = Thinking::No;
      next.hint = finished->result;
      show(next);
    }
  }
}

void ChessActivity::tapSquare(const int square) {
  if (game.getState() != ChessGame::State::Playing || game.isReaderTurn()) return;
  // The player does not wait for the hint.
  if (job) stopThinking();
  View next = view;
  next.thinking = Thinking::No;
  next.panel = Panel::Buttons;
  next.hint = {};
  const ChessPosition& position = game.getPosition();

  if (view.selected != ChessPosition::NO_SQUARE && (view.targets >> square) & 1) {
    const ChessMove move{static_cast<uint8_t>(view.selected), static_cast<uint8_t>(square)};
    const int rank = square / ChessPosition::SIZE;
    if (position.getPiece(move.from) != ChessPiece::Pawn || (rank != 0 && rank != ChessPosition::SIZE - 1)) {
      playMove(move);
      return;
    }
    next.panel = Panel::Promotion;
    next.promotionTo = move.to;
    show(next);
    return;
  }

  const bool ownPiece =
      position.getPiece(square) != ChessPiece::None && position.isWhite(square) == position.isWhiteToMove();
  next.selected =
      ownPiece && square != view.selected ? static_cast<int8_t>(square) : static_cast<int8_t>(ChessPosition::NO_SQUARE);
  next.targets = 0;
  if (next.selected != ChessPosition::NO_SQUARE) {
    ChessPosition::MoveList list;
    position.listLegalMoves(list);
    for (const ChessMove& move : list) {
      if (move.from == square) next.targets |= uint64_t{1} << move.to;
    }
  }
  show(next);
}

int ChessActivity::getPanelButtonCount() const {
  switch (view.panel) {
    case Panel::Promotion:
      return std::size(PROMOTIONS);
    case Panel::NewGame:
      return view.level == ChessGame::Level::TwoPlayers ? 2 : 3;
    default:
      return 2;
  }
}

void ChessActivity::tapPanel(const Layout& layout, const int x, const int y) {
  const int count = getPanelButtonCount();
  int button = 0;
  while (button < count && !contains(getPart(layout.buttons, button, count), x, y)) button++;
  if (button == count) return;

  if (view.panel == Panel::Promotion) {
    playMove({static_cast<uint8_t>(view.selected), view.promotionTo, PROMOTIONS[button]});
  } else if (view.panel == Panel::NewGame) {
    const bool goOn = button == count - 1;
    if (!goOn) {
      stopThinking();
      game.start(button == 0);
      saveGame();
    }
    showGame();
  } else if (button == 0) {
    if (!game.canUndo()) return;
    stopThinking();
    game.undo();
    showGame();
    saveGame();
  } else {
    if (job && job->purpose == Thinking::Hint) stopThinking();
    showGame();
    View next = view;
    next.panel = Panel::NewGame;
    show(next);
  }
}

bool ChessActivity::onTouchTap(const int16_t x, const int16_t y) {
  if (view.help) {
    toggleHelp();
    return true;
  }
  const Layout layout = getLayout();
  for (int i = 0; i < ChessGame::LEVELS; ++i) {
    if (!contains(getPart(layout.levels, i, ChessGame::LEVELS), x, y)) continue;
    if (static_cast<ChessGame::Level>(i) != game.getLevel()) {
      stopThinking();
      game.setLevel(static_cast<ChessGame::Level>(i));
      showGame();
    }
    return true;
  }
  if (contains(layout.board, x, y)) {
    for (int square = 0; square < ChessPosition::SQUARES; ++square) {
      if (contains(getSquare(layout, square, view.playerWhite), x, y)) tapSquare(square);
    }
  } else if (contains(layout.buttons, x, y)) {
    tapPanel(layout, x, y);
  }
  return true;
}

ChessActivity::Layout ChessActivity::getLayout() const {
  const Rect content = GameDrawing::getContent(renderer);
  constexpr int BOARD_SIZE = ChessPosition::SIZE * SQUARE_SIZE;
  const int messageHeight = MESSAGE_LINES * renderer.getLineHeight(UI_12_FONT_ID);

  Layout layout;
  layout.levels = Rect(content.x, content.y, content.width, LEVELS_HEIGHT);
  layout.buttons = Rect(content.x, content.y + content.height - PANEL_HEIGHT, content.width, PANEL_HEIGHT);
  const int top = layout.levels.y + LEVELS_HEIGHT;
  const int gap = std::max(0, (layout.buttons.y - top - messageHeight - BOARD_SIZE) / 3);
  layout.message = Rect(content.x, top + gap, content.width, messageHeight);
  layout.board = Rect((renderer.getScreenWidth() - BOARD_SIZE) / 2, layout.message.y + messageHeight + gap, BOARD_SIZE,
                      BOARD_SIZE);
  return layout;
}

// The player's own pieces start at the bottom.
Rect ChessActivity::getSquare(const Layout& layout, const int square, const bool playerWhite) {
  const int file = square % ChessPosition::SIZE;
  const int rank = square / ChessPosition::SIZE;
  const int column = playerWhite ? file : ChessPosition::SIZE - 1 - file;
  const int row = playerWhite ? ChessPosition::SIZE - 1 - rank : rank;
  return Rect(layout.board.x + column * SQUARE_SIZE, layout.board.y + row * SQUARE_SIZE, SQUARE_SIZE, SQUARE_SIZE);
}

void ChessActivity::drawPiece(const ChessPiece piece, const bool white, const int x, const int y) const {
  const auto& pictures = (white ? WhiteChessPieces : BlackChessPieces)[static_cast<int>(piece) - 1];
  for (int layer = 0; layer < 2; ++layer) {
    for (int row = 0; row < CHESS_PIECE_SIZE; ++row) {
      for (int column = 0; column < CHESS_PIECE_SIZE; ++column) {
        const uint8_t byte = pictures[layer][row * (CHESS_PIECE_SIZE / 8) + column / 8];
        if (byte & (0x80 >> (column % 8))) renderer.drawPixel(x + column, y + row, layer == 1);
      }
    }
  }
}

void ChessActivity::drawBoard(const View& shown, const Layout& layout) const {
  const ChessPosition& position = shown.position;
  renderer.drawRect(layout.board.x - 2, layout.board.y - 2, layout.board.width + 4, layout.board.height + 4, 2, true);
  for (int square = 0; square < ChessPosition::SQUARES; ++square) {
    const Rect rect = getSquare(layout, square, shown.playerWhite);
    const bool dark = (square % ChessPosition::SIZE + square / ChessPosition::SIZE) % 2 == 0;
    if (dark) renderer.fillRectDither(rect.x, rect.y, rect.width, rect.height, Color::LightGray);

    const bool chosen =
        square == shown.selected || (shown.hint.isValid() && (square == shown.hint.from || square == shown.hint.to));
    const bool moved = shown.lastMove.isValid() && (square == shown.lastMove.from || square == shown.lastMove.to);
    if (chosen || moved) {
      renderer.drawRect(rect.x, rect.y, rect.width, rect.height, chosen ? SELECTED_BORDER : LAST_MOVE_BORDER, true);
    }

    const ChessPiece piece = position.getPiece(square);
    constexpr int INSET = (SQUARE_SIZE - CHESS_PIECE_SIZE) / 2;
    if (piece != ChessPiece::None) drawPiece(piece, position.isWhite(square), rect.x + INSET, rect.y + INSET);

    if (!((shown.targets >> square) & 1)) continue;
    if (piece == ChessPiece::None) {
      GameDrawing::drawDisc(renderer, rect.x + SQUARE_SIZE / 2, rect.y + SQUARE_SIZE / 2, TARGET_RADIUS, true);
    } else {
      renderer.drawRoundedRect(rect.x + 1, rect.y + 1, SQUARE_SIZE - 2, SQUARE_SIZE - 2, 4, SQUARE_SIZE / 2 - 1, true);
    }
  }

  // The names of the squares: numbers at the left edge, letters at the bottom.
  for (int i = 0; i < ChessPosition::SIZE; ++i) {
    const int left = i * ChessPosition::SIZE + (shown.playerWhite ? 0 : ChessPosition::SIZE - 1);
    const int low = i + (shown.playerWhite ? 0 : (ChessPosition::SIZE - 1) * ChessPosition::SIZE);
    const Rect leftSquare = getSquare(layout, left, shown.playerWhite);
    const Rect lowSquare = getSquare(layout, low, shown.playerWhite);
    const char number[] = {static_cast<char>('1' + i), '\0'};
    const char letter[] = {static_cast<char>('a' + i), '\0'};
    renderer.drawText(SMALL_FONT_ID, leftSquare.x + 3, leftSquare.y, number);
    renderer.drawText(SMALL_FONT_ID, lowSquare.x + SQUARE_SIZE - 3 - renderer.getTextWidth(SMALL_FONT_ID, letter),
                      lowSquare.y + SQUARE_SIZE - renderer.getLineHeight(SMALL_FONT_ID), letter);
  }
}

std::string ChessActivity::getStatus(const View& shown) {
  const bool whiteToMove = shown.position.isWhiteToMove();
  const bool twoPlayers = shown.level == ChessGame::Level::TwoPlayers;
  if (shown.panel == Panel::NewGame) return tr(STR_CHESS_ASK_NEW);
  if (shown.panel == Panel::Promotion) return tr(STR_CHESS_ASK_PROMOTION);
  switch (shown.state) {
    case ChessGame::State::Checkmate:
      if (twoPlayers) return format(tr(STR_CHESS_WINS), getColorName(!whiteToMove));
      return whiteToMove == shown.playerWhite ? tr(STR_CHESS_READER_WINS) : tr(STR_CHESS_YOU_WIN);
    case ChessGame::State::Stalemate:
      return tr(STR_CHESS_STALEMATE);
    case ChessGame::State::Repetition:
      return tr(STR_CHESS_REPETITION);
    case ChessGame::State::FiftyMoves:
      return tr(STR_CHESS_FIFTY_MOVES);
    case ChessGame::State::TooFewPieces:
      return tr(STR_CHESS_TOO_FEW);
    case ChessGame::State::Playing:
      break;
  }
  if (shown.thinking == Thinking::Move) return tr(STR_CHESS_THINKING);
  if (shown.thinking == Thinking::Hint) return tr(STR_CHESS_HINT_THINKING);
  if (shown.hint.isValid()) {
    return format(tr(STR_CHESS_HINT_MOVE), getPieceName(shown.position.getPiece(shown.hint.from)),
                  getSquareName(shown.hint.to).c_str());
  }
  const bool check = shown.position.isInCheck();
  if (!twoPlayers) return check ? tr(STR_CHESS_YOUR_CHECK) : tr(STR_CHESS_YOUR_TURN);
  return format(check ? tr(STR_CHESS_CHECK) : tr(STR_CHESS_TURN), getColorName(whiteToMove));
}

std::string ChessActivity::getLastMoveText(const View& shown) {
  if (!shown.lastMove.isValid()) return "";
  const ChessMove& move = shown.lastMove;
  const bool white = !shown.position.isWhiteToMove();
  const char* name = shown.level == ChessGame::Level::TwoPlayers ? getColorName(white)
                     : white == shown.playerWhite                ? tr(STR_GAME_YOU)
                                                                 : tr(STR_GAME_READER);
  const ChessPiece piece = move.promotion == ChessPiece::None ? shown.position.getPiece(move.to) : ChessPiece::Pawn;
  if (piece == ChessPiece::King && std::abs(move.to - move.from) == 2) return format(tr(STR_CHESS_CASTLED), name);
  return format(shown.lastWasCapture ? tr(STR_CHESS_TOOK) : tr(STR_CHESS_MOVED), name, getPieceName(piece),
                getSquareName(move.to).c_str());
}

void ChessActivity::drawMessage(const View& shown, const Layout& layout) const {
  const int lineHeight = layout.message.height / MESSAGE_LINES;
  const Rect first(layout.message.x, layout.message.y, layout.message.width, lineHeight);
  const Rect second(first.x, first.y + lineHeight, first.width, lineHeight);
  GameDrawing::drawTextIn(renderer, first, UI_12_FONT_ID, getStatus(shown).c_str(), true, true);
  GameDrawing::drawTextIn(renderer, second, UI_12_FONT_ID, getLastMoveText(shown).c_str());
}

void ChessActivity::drawPanel(const View& shown, const Layout& layout) const {
  const Rect& row = layout.buttons;
  if (shown.panel == Panel::Promotion) {
    constexpr int COUNT = std::size(PROMOTIONS);
    for (int i = 0; i < COUNT; ++i) {
      const Rect button = getPart(row, i, COUNT);
      drawButton(renderer, button, "", false);
      drawPiece(PROMOTIONS[i], shown.position.isWhiteToMove(), button.x + (button.width - CHESS_PIECE_SIZE) / 2,
                button.y + (button.height - CHESS_PIECE_SIZE) / 2);
    }
  } else if (shown.panel == Panel::NewGame) {
    if (shown.level == ChessGame::Level::TwoPlayers) {
      drawButton(renderer, getPart(row, 0, 2), tr(STR_GAME_NEW), false);
      drawButton(renderer, getPart(row, 1, 2), tr(STR_CHESS_GO_ON), true);
    } else {
      drawButton(renderer, getPart(row, 0, 3), tr(STR_CHESS_PLAY_WHITE), false);
      drawButton(renderer, getPart(row, 1, 3), tr(STR_CHESS_PLAY_BLACK), false);
      drawButton(renderer, getPart(row, 2, 3), tr(STR_CHESS_GO_ON), true);
    }
  } else {
    if (shown.canUndo) drawButton(renderer, getPart(row, 0, 2), tr(STR_CHESS_UNDO), false);
    drawButton(renderer, getPart(row, 1, 2), tr(STR_GAME_NEW), shown.state != ChessGame::State::Playing);
  }
}

void ChessActivity::render(RenderLock&&) {
  taskENTER_CRITICAL(&viewMutex);
  const View shown = view;
  taskEXIT_CRITICAL(&viewMutex);

  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight),
                 shown.help ? tr(STR_GAME_HOW_TITLE) : tr(STR_CHESS));
  if (shown.help) {
    GameDrawing::drawHelp(renderer,
                          {tr(STR_CHESS_HOW_GOAL), tr(STR_CHESS_HOW_MOVE), tr(STR_CHESS_HOW_SPECIAL),
                           tr(STR_CHESS_HOW_LEVELS), tr(STR_CHESS_HOW_HELP), tr(STR_CHESS_HOW_SAVED)},
                          tr(STR_GAME_START));
  } else {
    const Layout layout = getLayout();
    for (int i = 0; i < ChessGame::LEVELS; ++i) {
      drawButton(renderer, getPart(layout.levels, i, ChessGame::LEVELS), I18N.get(LEVEL_NAMES[i]),
                 static_cast<ChessGame::Level>(i) == shown.level);
    }
    drawMessage(shown, layout);
    drawBoard(shown, layout);
    drawPanel(shown, layout);
  }
  const bool canHint = !shown.help && shown.state == ChessGame::State::Playing && shown.thinking == Thinking::No;
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), "", canHint ? tr(STR_CHESS_HINT) : "", shown.help ? "" : tr(STR_GAME_HELP));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  if (drawnBefore && shown.help == drawnHelp && partialUpdates < MAX_PARTIAL_UPDATES) {
    renderer.displayChanges();
    partialUpdates++;
  } else {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);  // Also removes the traces of partial updates
    partialUpdates = 0;
  }
  drawnBefore = true;
  drawnHelp = shown.help;
}
