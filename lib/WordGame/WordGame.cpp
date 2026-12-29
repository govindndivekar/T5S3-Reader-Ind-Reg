#include "WordGame.h"

#include <algorithm>
#include <cstring>
#include <sstream>

#include "WordGameWords.h"

namespace {
constexpr const char* SAVE_HEADER = "wordgame2";
constexpr const char* SAVE_HEADER_WITHOUT_HINTS = "wordgame1";
constexpr uint8_t FIRST_LETTER = 1;

bool isWord(const std::string& text) {
  return text.size() == WordGame::LETTERS &&
         std::all_of(text.begin(), text.end(), [](const char c) { return c >= 'a' && c <= 'z'; });
}

WordGame::Word toWord(const std::string& text) {
  WordGame::Word word;
  std::copy_n(text.begin(), word.size(), word.begin());
  return word;
}
}  // namespace

WordGame::WordGame(const uint32_t seed) { setAnswer(seed); }

void WordGame::setAnswer(const uint32_t index) {
  answerIndex = static_cast<uint16_t>(index % WordGameWords::ANSWER_COUNT);
  std::copy_n(WordGameWords::ANSWERS + answerIndex * LETTERS, LETTERS, answer.begin());
  guessCount = 0;
  typedCount = 0;
  revealed = FIRST_LETTER;  // the first letter is always given
  clue = false;
}

void WordGame::next() {
  if (getState() != State::Playing) setAnswer(answerIndex + 1u);
}

bool WordGame::typeLetter(const char letter) {
  if (getState() != State::Playing || typedCount == LETTERS || letter < 'a' || letter > 'z') return false;
  typed[typedCount++] = letter;
  return true;
}

bool WordGame::deleteLetter() {
  if (typedCount == 0) return false;
  typedCount--;
  return true;
}

WordGame::Submit WordGame::submit() {
  if (getState() != State::Playing) return Submit::Finished;
  if (typedCount < LETTERS) return Submit::TooShort;
  // An answer that a later version dropped from the lists must stay solvable.
  if (typed != answer && !isKnownWord(typed)) return Submit::UnknownWord;
  if (std::find(guesses.begin(), guesses.begin() + guessCount, typed) != guesses.begin() + guessCount) {
    return Submit::AlreadyTried;
  }

  guesses[guessCount++] = typed;
  typedCount = 0;
  const State state = getState();
  if (state != State::Playing) score.played++;
  if (state == State::Won) {
    score.won++;
    score.streak++;
    score.bestStreak = std::max(score.bestStreak, score.streak);
  } else if (state == State::Lost) {
    score.streak = 0;
  }
  return Submit::Accepted;
}

WordGame::State WordGame::getState() const {
  if (guessCount > 0 && guesses[guessCount - 1] == answer) return State::Won;
  return guessCount == MAX_GUESSES ? State::Lost : State::Playing;
}

WordGame::Marks WordGame::mark(const Word& guess, const Word& answer) {
  Marks marks;
  marks.fill(Mark::Absent);
  Word left = answer;  // letters of the answer that no letter of the guess has used up
  for (int i = 0; i < LETTERS; ++i) {
    if (guess[i] == answer[i]) {
      marks[i] = Mark::Correct;
      left[i] = '\0';
    }
  }
  for (int i = 0; i < LETTERS; ++i) {
    if (marks[i] == Mark::Correct) continue;
    const auto found = std::find(left.begin(), left.end(), guess[i]);
    if (found != left.end()) {
      marks[i] = Mark::Present;
      *found = '\0';
    }
  }
  return marks;
}

char WordGame::getKnownLetter(const int index) const {
  if (revealed & (1 << index)) return answer[index];
  for (int guess = 0; guess < guessCount; ++guess) {
    if (guesses[guess][index] == answer[index]) return answer[index];
  }
  return '\0';
}

bool WordGame::revealLetter() {
  int unknown = 0;
  int first = 0;
  for (int i = LETTERS - 1; i >= 0; --i) {
    if (getKnownLetter(i) != '\0') continue;
    unknown++;
    first = i;
  }
  if (getState() != State::Playing || unknown <= 1) return false;
  revealed |= 1 << first;
  return true;
}

std::string WordGame::makeClue(const std::string& definitions, const std::string& answer) {
  std::string masked;
  std::istringstream in(definitions);
  for (std::string line; std::getline(in, line);) {
    // Meanings are numbered. Headings and example sentences are not.
    const size_t start = line.find(". ");
    if (start == std::string::npos || start == 0 || line.find_first_not_of("0123456789") != start) continue;
    line.erase(0, start + 2);
    std::string lowercase = line;
    std::transform(line.begin(), line.end(), lowercase.begin(),
                   [](const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    size_t at = lowercase.find(answer);
    // "Villa" is also a person: "Mexican revolutionary leader (1877-1923)". Such names make poor clues.
    const size_t year = line.find("(1");
    const bool person = year != std::string::npos && line.find_first_not_of("0123456789", year + 1) == year + 5;
    if (at == std::string::npos && !person) return line;
    if (!masked.empty()) continue;
    while (at != std::string::npos) {
      line.replace(at, answer.size(), "___");
      lowercase.replace(at, answer.size(), "___");
      at = lowercase.find(answer, at);
    }
    masked = line;
  }
  return masked;
}

WordGame::Mark WordGame::getLetterMark(const char letter) const {
  Mark best = Mark::None;
  for (int i = 0; i < LETTERS; ++i) {
    if ((revealed & (1 << i)) && answer[i] == letter) return Mark::Correct;
  }
  for (int guess = 0; guess < guessCount; ++guess) {
    const Marks marks = getMarks(guess);
    for (int i = 0; i < LETTERS; ++i) {
      if (guesses[guess][i] == letter) best = std::max(best, marks[i]);
    }
  }
  return best;
}

bool WordGame::isKnownWord(const Word& word) {
  int first = 0;
  int last = WordGameWords::GUESS_COUNT;
  while (first < last) {
    const int middle = (first + last) / 2;
    const int order = std::memcmp(WordGameWords::GUESSES + middle * LETTERS, word.data(), LETTERS);
    if (order == 0) return true;
    if (order < 0) {
      first = middle + 1;
    } else {
      last = middle;
    }
  }
  return false;
}

std::string WordGame::save() const {
  std::string text = SAVE_HEADER;
  const auto add = [&text](const unsigned value) { text += " " + std::to_string(value); };
  add(score.played);
  add(score.won);
  add(score.streak);
  add(score.bestStreak);
  add(answerIndex);
  // The answer itself is kept too: its place in the list changes when the list does.
  text += " " + getAnswer();
  add(guessCount);
  for (int i = 0; i < guessCount; ++i) text.append(" ").append(guesses[i].begin(), guesses[i].end());
  add(revealed);
  add(clue);
  return text + "\n";
}

bool WordGame::load(const std::string& text) {
  std::istringstream in(text);
  std::string header;
  std::string word;
  WordGame loaded;
  in >> header >> loaded.score.played >> loaded.score.won >> loaded.score.streak >> loaded.score.bestStreak;
  unsigned index = 0;
  unsigned count = 0;
  in >> index >> word >> count;
  if (!in || (header != SAVE_HEADER && header != SAVE_HEADER_WITHOUT_HINTS) || !isWord(word) || count > MAX_GUESSES)
    return false;
  loaded.setAnswer(index);
  loaded.answer = toWord(word);
  for (unsigned i = 0; i < count; ++i) {
    if (!(in >> word) || !isWord(word)) return false;
    loaded.guesses[i] = toWord(word);
  }
  loaded.guessCount = static_cast<uint8_t>(count);
  if (header == SAVE_HEADER) {
    unsigned revealedLetters = 0;
    if (!(in >> revealedLetters >> loaded.clue) || revealedLetters >= (1u << LETTERS)) return false;
    loaded.revealed = static_cast<uint8_t>(revealedLetters);
  }
  *this = loaded;
  return true;
}
