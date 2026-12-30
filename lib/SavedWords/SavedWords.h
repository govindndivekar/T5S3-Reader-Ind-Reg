#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

// The words saved for revision, and when each one is due again.
//
// Every card is in a box. A card that was known moves up one box and comes back after a longer time; one that was
// forgotten starts again in box 0. Days are counted from 1970 in local time. NO_CLOCK stands for a clock that is not
// set: every card is due then, the ones known least often first.
class SavedWords {
 public:
  struct Card {
    std::string word;
    int box = 0;
    int32_t dueDay = 0;  // 0 is due now
  };

  static constexpr int32_t NO_CLOCK = 0;
  static constexpr int BOXES = 7;

  static int32_t getDay(const std::tm& localTime);

  // One line for each card. Damaged lines are left out.
  void load(const std::string& text);
  std::string save() const;

  bool contains(const std::string& word) const { return find(word) != nullptr; }
  bool add(const std::string& word);  // false if the word is empty, too long or already there
  bool remove(const std::string& word);
  int size() const { return static_cast<int>(cards.size()); }

  // The words to revise, least known first and otherwise shuffled: those that are due, or all of them.
  std::vector<std::string> pick(int32_t today, bool all, uint32_t seed) const;

  // Known early, before it is due, leaves a card where it is.
  void answer(const std::string& word, bool known, int32_t today);

  // Days until the next card is due. 0 if one is due today, or there are no cards.
  int getDaysToNext(int32_t today) const;

 private:
  static bool isDue(const Card& card, int32_t today);
  const Card* find(const std::string& word) const;

  std::vector<Card> cards;
};
