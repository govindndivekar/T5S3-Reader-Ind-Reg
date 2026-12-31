#pragma once

#include <ChessGame.h>

#include <memory>
#include <string>

#include "../Activity.h"
#include "components/UITheme.h"

// Chess against the reader or between two people. Works without a network connection.
class ChessActivity final : public Activity {
 public:
  ChessActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Chess", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  bool preventAutoSleep() override { return job != nullptr; }
  void render(RenderLock&&) override;

 private:
  // What the row at the bottom offers.
  enum class Panel : uint8_t { Buttons, NewGame, Promotion };
  enum class Thinking : uint8_t { No, Move, Hint };

  // Everything that render() draws. The game itself has a list of moves, which only the main task may touch.
  struct View {
    ChessPosition position;
    ChessGame::Level level = ChessGame::Level::Easy;
    ChessGame::State state = ChessGame::State::Playing;
    ChessMove lastMove;
    ChessMove hint;
    uint64_t targets = 0;  // a bit for each square that the selected piece can go to
    int8_t selected = ChessPosition::NO_SQUARE;
    uint8_t promotionTo = 0;
    bool playerWhite = true;
    bool lastWasCapture = false;
    bool canUndo = false;
    bool help = false;
    Panel panel = Panel::Buttons;
    Thinking thinking = Thinking::No;
  };
  struct Layout {
    Rect levels;
    Rect message;
    Rect board;
    Rect buttons;
  };
  struct Job;  // the search for a move, in a task of its own

  Layout getLayout() const;
  static Rect getSquare(const Layout& layout, int square, bool playerWhite);

  void show(const View& next);
  void showGame();  // after the game has changed
  void saveGame() const;
  void toggleHelp();
  void think(Thinking purpose);
  void stopThinking();
  void playMove(const ChessMove& move);
  void tapSquare(int square);
  void tapPanel(const Layout& layout, int x, int y);
  int getPanelButtonCount() const;

  void drawBoard(const View& shown, const Layout& layout) const;
  void drawPiece(ChessPiece piece, bool white, int x, int y) const;
  void drawMessage(const View& shown, const Layout& layout) const;
  void drawPanel(const View& shown, const Layout& layout) const;
  static std::string getStatus(const View& shown);
  static std::string getLastMoveText(const View& shown);

  ChessGame game;
  std::shared_ptr<Job> job;
  View view;  // changed by the main task under viewMutex, read by the render task
  portMUX_TYPE viewMutex = portMUX_INITIALIZER_UNLOCKED;

  // What the screen shows, for the render task only.
  bool drawnBefore = false;
  bool drawnHelp = false;
  int partialUpdates = 0;
};
