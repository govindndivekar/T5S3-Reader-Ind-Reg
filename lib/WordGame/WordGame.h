#pragma once

#include <array>
#include <cstdint>
#include <string>

// The rules, word lists and score of the word game: find a hidden word of five letters in six guesses.
// Holds no pointers, so that a game can be copied for drawing while the player types on.
class WordGame {
 public:
  static constexpr int LETTERS = 5;
  static constexpr int MAX_GUESSES = 6;

  enum class Mark : uint8_t { None, Absent, Present, Correct };
  enum class State : uint8_t { Playing, Won, Lost };
  enum class Submit : uint8_t { Accepted, TooShort, UnknownWord, AlreadyTried, Finished };

  using Word = std::array<char, LETTERS>;  // lowercase, not terminated
  using Marks = std::array<Mark, LETTERS>;

  struct Score {
    uint16_t played = 0;
    uint16_t won = 0;
    uint16_t streak = 0;
    uint16_t bestStreak = 0;
  };

  // Starts with an empty score. The seed picks the place in the answer list to start from.
  explicit WordGame(uint32_t seed = 0);

  // Goes to the next answer. Only possible when the game is finished.
  void next();

  bool typeLetter(char letter);
  bool deleteLetter();
  Submit submit();

  State getState() const;
  int getGuessCount() const { return guessCount; }
  const Word& getGuess(int index) const { return guesses[index]; }
  Marks getMarks(int index) const { return mark(guesses[index], answer); }
  // The letters typed for the next guess.
  int getTypedCount() const { return typedCount; }
  char getTyped(int index) const { return typed[index]; }
  // The best mark this letter got in any guess.
  Mark getLetterMark(char letter) const;
  // The letter at this place of the answer if the player knows it, from a hint or an earlier guess; otherwise '\0'.
  char getKnownLetter(int index) const;
  // Shows the first letter that is not known yet. Returns false if only one letter is left to find.
  bool revealLetter();
  // Whether the player asked for the clue about this word's meaning.
  bool hasClue() const { return clue; }
  void useClue() { clue = true; }
  std::string getAnswer() const { return {answer.begin(), answer.end()}; }
  const Score& getScore() const { return score; }

  // The game as text to keep on the SD card. Letters that were not submitted are left out.
  std::string save() const;
  // Leaves the game as it is and returns false if the text is damaged.
  bool load(const std::string& text);

  static Marks mark(const Word& guess, const Word& answer);
  static bool isKnownWord(const Word& word);
  // Picks a meaning that does not contain the answer from the text of a dictionary. Empty if there is none.
  static std::string makeClue(const std::string& definitions, const std::string& answer);

 private:
  void setAnswer(uint32_t index);

  uint16_t answerIndex = 0;
  Word answer{};
  std::array<Word, MAX_GUESSES> guesses{};
  uint8_t guessCount = 0;
  Word typed{};
  uint8_t typedCount = 0;
  uint8_t revealed = 0;  // one bit for each letter of the answer
  bool clue = false;
  Score score;
};
