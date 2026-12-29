#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "lib/WordGame/WordGame.h"
#include "lib/WordGame/WordGameWords.h"

namespace {
int failures = 0;

#define CHECK(condition)                                       \
  do {                                                         \
    if (!(condition)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
      failures++;                                              \
    }                                                          \
  } while (0)

WordGame::Word word(const char* text) {
  WordGame::Word result;
  std::memcpy(result.data(), text, result.size());
  return result;
}

std::string marks(const char* guess, const char* answer) {
  std::string text;
  for (const auto mark : WordGame::mark(word(guess), word(answer))) {
    text += mark == WordGame::Mark::Correct ? 'C' : mark == WordGame::Mark::Present ? 'p' : '.';
  }
  return text;
}

WordGame::Submit play(WordGame& game, const std::string& guess) {
  while (game.deleteLetter()) {
  }
  for (const char c : guess) game.typeLetter(c);
  return game.submit();
}

// A game with a known answer and an empty score.
WordGame gameFor(const std::string& answer) {
  WordGame game;
  CHECK(game.load("wordgame1 0 0 0 0 7 " + answer + " 0\n"));
  return game;
}

void testMarks() {
  CHECK(marks("crane", "crane") == "CCCCC");
  CHECK(marks("nacre", "crane") == "ppppC");
  CHECK(marks("moist", "crane") == ".....");
  // A repeated letter is marked only as often as the answer has it, and exact places come first.
  CHECK(marks("allow", "llama") == "pCp..");
  CHECK(marks("geese", "there") == "..C.C");
  CHECK(marks("speed", "abide") == "..p.p");
  CHECK(marks("eerie", "their") == "p.pC.");
}

void testLists() {
  std::set<std::string> answers;
  CHECK(std::strlen(WordGameWords::ANSWERS) == static_cast<size_t>(WordGameWords::ANSWER_COUNT) * 5);
  CHECK(std::strlen(WordGameWords::GUESSES) == static_cast<size_t>(WordGameWords::GUESS_COUNT) * 5);
  for (int i = 0; i < WordGameWords::ANSWER_COUNT; ++i) {
    const char* answer = WordGameWords::ANSWERS + i * 5;
    CHECK(WordGame::isKnownWord(word(answer)));
    answers.insert(std::string(answer, 5));
  }
  CHECK(static_cast<int>(answers.size()) == WordGameWords::ANSWER_COUNT);
  for (int i = 1; i < WordGameWords::GUESS_COUNT; ++i) {
    CHECK(std::memcmp(WordGameWords::GUESSES + (i - 1) * 5, WordGameWords::GUESSES + i * 5, 5) < 0);
  }
  CHECK(WordGame::isKnownWord(word("color")));
  CHECK(WordGame::isKnownWord(word("cards")));
  CHECK(!WordGame::isKnownWord(word("aaaaa")));
  CHECK(!WordGame::isKnownWord(word("zzzzz")));
}

void testPlaying() {
  WordGame game = gameFor("crane");
  CHECK(!game.deleteLetter());
  CHECK(play(game, "cran") == WordGame::Submit::TooShort);
  CHECK(!game.typeLetter('A'));
  CHECK(game.typeLetter('k'));
  CHECK(!game.typeLetter('s'));
  CHECK(game.submit() == WordGame::Submit::Accepted);  // crank
  CHECK(game.getTypedCount() == 0);
  CHECK(play(game, "xxxxx") == WordGame::Submit::UnknownWord);
  CHECK(play(game, "crank") == WordGame::Submit::AlreadyTried);
  CHECK(play(game, "nacre") == WordGame::Submit::Accepted);
  CHECK(game.getGuessCount() == 2);
  CHECK(game.getLetterMark('c') == WordGame::Mark::Correct);  // the later "present" does not take this back
  CHECK(game.getLetterMark('e') == WordGame::Mark::Correct);
  CHECK(game.getLetterMark('k') == WordGame::Mark::Absent);
  CHECK(game.getLetterMark('z') == WordGame::Mark::None);
  game.next();  // not while playing
  CHECK(game.getAnswer() == "crane");
  CHECK(play(game, "crane") == WordGame::Submit::Accepted);
  CHECK(game.getState() == WordGame::State::Won);
  CHECK(!game.typeLetter('a'));
  CHECK(game.submit() == WordGame::Submit::Finished);
  CHECK(game.getScore().played == 1 && game.getScore().won == 1);
  game.next();
  CHECK(game.getState() == WordGame::State::Playing && game.getGuessCount() == 0);
  CHECK(game.getAnswer() == std::string(WordGameWords::ANSWERS + 8 * 5, 5));
}

void testLosing() {
  WordGame game = gameFor("crane");
  play(game, "crane");
  CHECK(game.getScore().streak == 1);
  CHECK(game.load("wordgame1 1 1 1 1 7 crane 0"));
  for (const char* guess : {"moist", "bulky", "forth", "swing", "plumb", "vivid"}) {
    CHECK(play(game, guess) == WordGame::Submit::Accepted);
  }
  CHECK(game.getState() == WordGame::State::Lost);
  CHECK(game.getScore().played == 2 && game.getScore().won == 1);
  CHECK(game.getScore().streak == 0 && game.getScore().bestStreak == 1);
}

void testSaving() {
  WordGame game = gameFor("crane");
  play(game, "crank");
  game.typeLetter('a');
  WordGame copy;
  CHECK(copy.load(game.save()));
  CHECK(copy.getAnswer() == "crane" && copy.getGuessCount() == 1 && copy.getTypedCount() == 0);
  CHECK(copy.save() == game.save());

  const std::string before = copy.save();
  const std::string good = game.save();
  for (size_t length = 0; length < good.size() - 1 - 1; ++length) CHECK(!copy.load(good.substr(0, length)));
  CHECK(!copy.load(""));
  CHECK(!copy.load("wordgame9 0 0 0 0 7 crane 0"));
  CHECK(!copy.load("wordgame1 0 0 0 0 7 crane 9"));
  CHECK(!copy.load("wordgame1 0 0 0 0 7 CRANE 0"));
  CHECK(!copy.load("wordgame1 0 0 0 0 7 crane 2 crank"));
  CHECK(copy.getAnswer() == "crane");

  // An answer from an older list can still be found, and a place past the end of the list wraps around.
  WordGame old;
  CHECK(old.load("wordgame1 0 0 0 0 65000 qqqqq 0"));
  CHECK(play(old, "qqqqq") == WordGame::Submit::Accepted && old.getState() == WordGame::State::Won);
  old.next();
  CHECK(old.getState() == WordGame::State::Playing);
}

void testHints() {
  WordGame game = gameFor("crane");  // saved by the version without hints
  CHECK(game.getKnownLetter(0) == 'c' && game.getKnownLetter(1) == '\0');
  CHECK(game.getLetterMark('c') == WordGame::Mark::Correct);
  play(game, "grain");
  CHECK(game.getKnownLetter(1) == 'r' && game.getKnownLetter(2) == 'a');
  CHECK(!game.hasClue());
  game.useClue();
  CHECK(game.revealLetter() && game.getKnownLetter(3) == 'n');
  CHECK(!game.revealLetter() && game.getKnownLetter(4) == '\0');  // the last letter is never given
  WordGame copy;
  CHECK(copy.load(game.save()));
  CHECK(copy.hasClue() && copy.getKnownLetter(3) == 'n' && copy.save() == game.save());
  play(game, "crane");
  CHECK(!game.revealLetter());
  game.next();
  CHECK(!game.hasClue() && game.getKnownLetter(0) == game.getAnswer()[0] && game.getKnownLetter(1) == '\0');

  const std::string river = "\x01river\n\x01noun\n1. a River bank\n\"the river\"\n2. a large stream\n";
  CHECK(WordGame::makeClue(river, "river") == "a large stream");
  CHECK(WordGame::makeClue("\x01river\n1. a River or rivers", "river") == "a ___ or ___s");
  CHECK(WordGame::makeClue("1. a leader (1877-1923)\n1. a house", "villa") == "a house");
  CHECK(WordGame::makeClue("1. a leader (1877-1923)", "villa") == "a leader (1877-1923)");
  CHECK(WordGame::makeClue("\x01river\nno meaning. here", "river").empty());
}
}  // namespace

int main() {
  testHints();
  testMarks();
  testLists();
  testPlaying();
  testLosing();
  testSaving();
  if (failures == 0) std::printf("All word game tests passed\n");
  return failures == 0 ? 0 : 1;
}
