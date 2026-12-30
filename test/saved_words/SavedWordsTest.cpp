#include <cstdio>
#include <cstdlib>
#include <set>

#include "lib/SavedWords/SavedWords.h"

#define EXPECT(condition)                                         \
  do {                                                            \
    if (!(condition)) {                                           \
      std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      std::exit(1);                                               \
    }                                                             \
  } while (false)

namespace {
using Words = std::vector<std::string>;
constexpr int32_t TODAY = 20817;

void testDay() {
  std::tm time{};
  for (std::time_t day = 0; day < 47000; ++day) {
    const std::time_t noon = day * 86400 + 43200;
    gmtime_r(&noon, &time);
    EXPECT(SavedWords::getDay(time) == day);
  }
}

void testSaving() {
  SavedWords cards;
  EXPECT(cards.add("ಮನೆ"));
  EXPECT(cards.add("ice cream"));
  EXPECT(!cards.add("ಮನೆ"));
  EXPECT(!cards.add(""));
  EXPECT(!cards.add("two\nlines"));
  EXPECT(!cards.add(std::string(201, 'a')));
  cards.answer("ice cream", true, TODAY);
  EXPECT(cards.save() == "0 0 ಮನೆ\n1 20818 ice cream\n");

  SavedWords loaded;
  loaded.load(cards.save());
  EXPECT(loaded.save() == cards.save());
  loaded.load("0 0 good\njunk\n9 0 box\n-1 0 box\n1 -5 day\n0 0\n0 0 \n1 2x\n0 0 good\n2 20 last");
  EXPECT(loaded.save() == "0 0 good\n2 20 last\n");
  EXPECT(loaded.remove("good"));
  EXPECT(!loaded.remove("good"));
  EXPECT(loaded.size() == 1 && loaded.contains("last"));
  loaded.load("");
  EXPECT(loaded.size() == 0 && loaded.getDaysToNext(TODAY) == 0);
}

void testSchedule() {
  SavedWords cards;
  cards.add("word");
  int32_t day = TODAY;
  for (const int wait : {1, 3, 7, 14, 30, 60, 60}) {
    EXPECT(cards.getDaysToNext(day) == 0);
    cards.answer("word", true, day);
    EXPECT(cards.getDaysToNext(day) == wait);
    EXPECT(cards.pick(day + wait - 1, false, 1).empty());
    const std::string before = cards.save();
    cards.answer("word", true, day);  // early
    EXPECT(cards.save() == before);
    day += wait;
    EXPECT(cards.pick(day, false, 1) == Words{"word"});
  }
  cards.answer("word", true, day);
  EXPECT(cards.pick(day - 1000, false, 1) == Words{"word"});  // the clock was set back
  cards.answer("word", false, day);
  EXPECT(cards.pick(day, false, 1) == Words{"word"});
  cards.answer("word", true, day);
  EXPECT(cards.getDaysToNext(day) == 1);
}

void testOrder() {
  SavedWords cards;
  for (int i = 0; i < 50; ++i) cards.add("new" + std::to_string(i));
  cards.add("known");
  cards.answer("known", true, SavedWords::NO_CLOCK);
  const Words first = cards.pick(SavedWords::NO_CLOCK, false, 1);
  EXPECT(first.size() == 51 && first.back() == "known");
  EXPECT(std::set<std::string>(first.begin(), first.end()).size() == 51);
  EXPECT(first != cards.pick(SavedWords::NO_CLOCK, false, 2));
  for (int i = 0; i < 50; ++i) cards.answer("new" + std::to_string(i), true, TODAY);
  EXPECT(cards.pick(TODAY, false, 1) == Words{"known"});
  EXPECT(cards.pick(TODAY, true, 1).size() == 51);
}
}  // namespace

int main() {
  testDay();
  testSaving();
  testSchedule();
  testOrder();
  std::puts("Saved words: all tests passed");
}
