#include "Dictionary.h"

#include <HalStorage.h>
#include <KannadaForms.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

namespace {

constexpr size_t MAX_TEXT_BYTES = 32 * 1024;

// The path of the one .idx file in a folder, without its extension. Empty if there is none.
std::string findIndex(const std::string& folder) {
  HalFile dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return "";
  char name[128];
  for (HalFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
    file.getName(name, sizeof(name));
    const size_t length = strlen(name);
    if (name[0] != '.' && length > 4 && strcmp(name + length - 4, ".idx") == 0) {
      return folder + "/" + std::string(name, length - 4);
    }
  }
  return "";
}

bool endsWith(const std::string& word, const char* ending, const size_t shortestStem) {
  const size_t length = strlen(ending);
  return word.size() >= length + shortestStem && word.compare(word.size() - length, length, ending) == 0;
}

bool isVowel(const char c) { return strchr("aeiou", c) != nullptr; }

}  // namespace

void Dictionary::open() {
  dictionaries.clear();
  std::vector<std::string> folders;
  {
    HalFile root = Storage.open(FOLDER);
    if (!root || !root.isDirectory()) return;
    char name[128];
    for (HalFile entry = root.openNextFile(); entry; entry = root.openNextFile()) {
      entry.getName(name, sizeof(name));
      if (name[0] != '.' && entry.isDirectory()) folders.push_back(std::string(FOLDER) + "/" + name);
    }
  }
  std::sort(folders.begin(), folders.end());
  for (const std::string& folder : folders) {
    const std::string index = findIndex(folder);
    StarDict dictionary;
    if (!index.empty() && dictionary.open(index)) {
      dictionaries.push_back(std::move(dictionary));
    } else {
      LOG_ERR("DICT", "No usable dictionary in %s", folder.c_str());
    }
  }
}

bool Dictionary::needsIndex() const {
  return std::any_of(dictionaries.begin(), dictionaries.end(), [](const StarDict& d) { return d.needsIndex(); });
}

void Dictionary::buildIndex(const std::function<void()>& yield) const {
  for (const StarDict& dictionary : dictionaries) {
    if (!dictionary.buildIndex(yield)) LOG_ERR("DICT", "Could not index a dictionary");
  }
}

std::vector<std::string> Dictionary::baseForms(const std::string& original) {
  if (KannadaForms::isKannada(original)) return KannadaForms::baseForms(original);
  std::string word = original;
  std::transform(word.begin(), word.end(), word.begin(),
                 [](const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  std::vector<std::string> forms;
  if (endsWith(word, "'s", 1)) {
    word.resize(word.size() - 2);
    forms.push_back(word);
  }
  const auto stem = [&word](const size_t cut) { return word.substr(0, word.size() - cut); };

  if (endsWith(word, "ies", 2)) forms.push_back(stem(3) + "y");
  if (endsWith(word, "s", 3) && !endsWith(word, "ss", 0)) {
    forms.push_back(stem(1));
    if (endsWith(word, "es", 2)) forms.push_back(stem(2));
  }
  if (endsWith(word, "men", 1)) forms.push_back(stem(2) + "an");

  for (const char* ending : {"ed", "ing", "er", "est"}) {
    if (!endsWith(word, ending, 2)) continue;
    const std::string base = stem(strlen(ending));
    const size_t n = base.size();
    if (base.back() == 'i') forms.push_back(base.substr(0, n - 1) + "y");
    // One vowel then one consonant points to a dropped "e": "hoping" is from "hope", since "hop" gives "hopping".
    const bool droppedE = n >= 2 && !isVowel(base[n - 1]) && isVowel(base[n - 2]) && (n < 3 || !isVowel(base[n - 3]));
    forms.push_back(droppedE ? base + "e" : base);
    forms.push_back(droppedE ? base : base + "e");
    if (n >= 3 && base[n - 1] == base[n - 2]) forms.push_back(base.substr(0, n - 1));
  }
  return forms;
}

Dictionary::Result Dictionary::lookUp(const std::vector<std::string>& spellings, std::string& text,
                                      std::string* source) const {
  if (dictionaries.empty()) return Result::NoDictionary;

  text.clear();
  std::vector<std::string> words;
  for (const std::string& spelling : spellings) {
    words.push_back(KannadaForms::isKannada(spelling) ? KannadaForms::withoutJoiners(spelling) : spelling);
    for (std::string& form : baseForms(words.back())) words.push_back(std::move(form));
  }

  // The earliest word wins, then the first dictionary that has it.
  bool failed = false;
  bool answered = false;
  for (const StarDict& dictionary : dictionaries) {
    size_t found;
    std::vector<StarDict::Entry> entries;
    if (!dictionary.findFirst(words, found, entries)) failed = true;
    if (entries.empty()) continue;

    std::string definition;
    for (const StarDict::Entry& entry : entries) {
      const size_t before = definition.size();
      if (before > 0) definition += '\n';
      definition += StarDict::HEADING;
      definition += entry.headword;
      const size_t headed = definition.size();
      if (!dictionary.readDefinition(entry, definition)) failed = true;
      if (definition.size() == headed) definition.resize(before);
      if (definition.size() > MAX_TEXT_BYTES) break;
    }
    if (definition.empty()) continue;
    text = std::move(definition);
    if (source) *source = dictionary.getName();
    if (found == 0) return Result::Found;
    words.resize(found);  // a later dictionary only wins with an earlier word
    answered = true;
  }
  if (answered) return Result::Found;
  return failed ? Result::ReadError : Result::NotFound;
}
