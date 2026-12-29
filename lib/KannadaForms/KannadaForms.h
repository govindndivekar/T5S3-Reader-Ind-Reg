#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Works out which dictionary words an inflected Kannada word could come from: ಮನೆಯಲ್ಲಿ gives ಮನೆ, ಮಾಡಿದನು gives ಮಾಡು.
namespace KannadaForms {

bool isKannada(const std::string& word);

// Drops the invisible joiners (U+200C, U+200D) that some books put inside words. Dictionaries leave them out.
std::string withoutJoiners(const std::string& word);

// The base forms, most likely first, without the word itself. Many are not real words: the dictionary decides.
std::vector<std::string> baseForms(const std::string& word, size_t limit = 80);

}  // namespace KannadaForms
