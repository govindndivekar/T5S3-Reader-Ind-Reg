#pragma once

#include <StarDict.h>

#include <functional>
#include <string>
#include <vector>

// Looks words up in the StarDict dictionaries on the SD card, one per folder in /dictionaries/.
class Dictionary {
 public:
  enum class Result { Found, NotFound, NoDictionary, ReadError };

  static constexpr const char* FOLDER = "/dictionaries";

  // Finds the installed dictionaries.
  void open();
  bool needsIndex() const;
  void buildIndex(const std::function<void()>& yield) const;

  // Tries each spelling as written, then its likely base forms. The first dictionary that knows the word answers.
  // text gets the definition as lines; see StarDict::readDefinition. source gets the name of the dictionary.
  Result lookUp(const std::vector<std::string>& spellings, std::string& text, std::string* source = nullptr) const;

  // Base forms an English or Kannada word could come from: "stories" gives "story", "making" gives "make" and "mak".
  static std::vector<std::string> baseForms(const std::string& word);

 private:
  std::vector<StarDict> dictionaries;
};
