#include "SavedWords.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <random>

namespace {
constexpr size_t MAX_WORD_BYTES = 200;
constexpr int DAYS_TO_WAIT[SavedWords::BOXES] = {0, 1, 3, 7, 14, 30, 60};

bool isUsable(const std::string& word) {
  return !word.empty() && word.size() <= MAX_WORD_BYTES && word.find_first_of("\r\n") == std::string::npos;
}
}  // namespace

int32_t SavedWords::getDay(const std::tm& localTime) {
  const int year = localTime.tm_year + 1900;
  return (year - 1970) * 365 + (year - 1969) / 4 + localTime.tm_yday;  // right until 2100
}

void SavedWords::load(const std::string& text) {
  cards.clear();
  for (size_t start = 0; start < text.size();) {
    const size_t end = std::min(text.find('\n', start), text.size());
    const std::string line = text.substr(start, end - start);
    start = end + 1;

    int box = 0;
    long dueDay = 0;
    int wordAt = 0;
    if (std::sscanf(line.c_str(), "%d %ld%n", &box, &dueDay, &wordAt) != 2 || wordAt == 0) continue;
    if (box < 0 || box >= BOXES || dueDay < 0 || dueDay > INT32_MAX) continue;
    if (static_cast<size_t>(wordAt) >= line.size() || line[wordAt] != ' ') continue;
    std::string word = line.substr(wordAt + 1);
    if (isUsable(word) && !contains(word)) cards.push_back({std::move(word), box, static_cast<int32_t>(dueDay)});
  }
}

std::string SavedWords::save() const {
  std::string text;
  for (const Card& card : cards) {
    text += std::to_string(card.box) + " " + std::to_string(card.dueDay) + " " + card.word + "\n";
  }
  return text;
}

const SavedWords::Card* SavedWords::find(const std::string& word) const {
  const auto it = std::find_if(cards.begin(), cards.end(), [&](const Card& card) { return card.word == word; });
  return it == cards.end() ? nullptr : &*it;
}

bool SavedWords::add(const std::string& word) {
  if (!isUsable(word) || contains(word)) return false;
  cards.push_back({word});
  return true;
}

bool SavedWords::remove(const std::string& word) {
  const Card* card = find(word);
  if (!card) return false;
  cards.erase(cards.begin() + (card - cards.data()));
  return true;
}

bool SavedWords::isDue(const Card& card, const int32_t today) {
  if (today == NO_CLOCK || card.dueDay <= today) return true;
  // A wait longer than the box allows means that the clock has been set back.
  return card.dueDay - today > DAYS_TO_WAIT[card.box];
}

std::vector<std::string> SavedWords::pick(const int32_t today, const bool all, const uint32_t seed) const {
  std::vector<const Card*> picked;
  for (const Card& card : cards) {
    if (all || isDue(card, today)) picked.push_back(&card);
  }
  std::shuffle(picked.begin(), picked.end(), std::minstd_rand(seed));
  std::stable_sort(picked.begin(), picked.end(), [](const Card* a, const Card* b) { return a->box < b->box; });
  std::vector<std::string> words;
  words.reserve(picked.size());
  for (const Card* card : picked) words.push_back(card->word);
  return words;
}

void SavedWords::answer(const std::string& word, const bool known, const int32_t today) {
  Card* card = const_cast<Card*>(find(word));
  if (!card) return;
  if (!known) {
    card->box = 0;
    card->dueDay = 0;
  } else if (isDue(*card, today)) {
    card->box = std::min(card->box + 1, BOXES - 1);
    card->dueDay = today == NO_CLOCK ? 0 : today + DAYS_TO_WAIT[card->box];
  }
}

int SavedWords::getDaysToNext(const int32_t today) const {
  int days = INT_MAX;
  for (const Card& card : cards) days = std::min(days, isDue(card, today) ? 0 : static_cast<int>(card.dueDay - today));
  return cards.empty() ? 0 : days;
}
