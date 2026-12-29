#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "lib/KannadaForms/KannadaForms.h"

namespace {

int failures = 0;

void check(const bool ok, const char* what) {
  if (ok) return;
  printf("FAIL: %s\n", what);
  ++failures;
}

struct Case {
  const char* word;
  const char* base;
  const char* rival;  // another real word that must not come before it
};

constexpr Case CASES[] = {
    // Nouns
    {"ಮನೆಯಲ್ಲಿ", "ಮನೆ", "ಮನ"},
    {"ಮನೆಗೆ", "ಮನೆ", "ಮನ"},
    {"ಪುಸ್ತಕಗಳನ್ನು", "ಪುಸ್ತಕ", nullptr},
    {"ಕಾಲದ", "ಕಾಲ", "ಕಾಲು"},
    {"ಕಾಲಕ್ಕೆ", "ಕಾಲ", "ಕಾಲು"},
    {"ಊರಿನಿಂದ", "ಊರು", nullptr},
    {"ಮಾತಿನಂತೆ", "ಮಾತು", "ಮಾತಿ"},
    {"ಸ್ನೇಹಿತರನ್ನು", "ಸ್ನೇಹಿತ", nullptr},
    {"ಸಾಮಾನ್ಯವಾಗಿ", "ಸಾಮಾನ್ಯ", nullptr},
    {"ಊರಿಗೆ", "ಊರು", nullptr},
    {"ದಾರಿಗೆ", "ದಾರಿ", "ದಾರು"},
    {"ಅಲ್ಲಿಗೆ", "ಅಲ್ಲಿ", "ಅಲ್ಲು"},
    // Verbs
    {"ಮಾಡಿದನು", "ಮಾಡು", "ಮಾಡಿಸು"},
    {"ಮಾಡುತ್ತಾರೆ", "ಮಾಡು", nullptr},
    {"ಕರೆದುಕೊಂಡು", "ಕರೆ", "ಕರು"},
    {"ಹೋಗುತ್ತಿದ್ದರು", "ಹೋಗು", nullptr},
    {"ಬಂದಿರಲಿಲ್ಲ", "ಬರು", "ಬಂದಿ"},
    {"ಕೊಟ್ಟನು", "ಕೊಡು", "ಕೊಟ್ಟ"},
    {"ನೋಡಿ", "ನೋಡು", "ನೋಡಿಸು"},
    // Pronouns
    {"ನನಗೆ", "ನಾನು", nullptr},
    {"ನಿಮ್ಮ", "ನೀವು", nullptr},
    {"ಅವರಿಗೆ", "ಅವರು", "ಅವರಿ"},
    {"ಅದರಲ್ಲಿ", "ಅದು", "ಅದರು"},
    // Particles
    {"ಯಾರೂ", "ಯಾರು", nullptr},
    {"ಒಂದೇ", "ಒಂದು", nullptr},
    {"ಇಲ್ಲೇ", "ಇಲ್ಲಿ", "ಇಲ್ಲ"},
};

}  // namespace

int main() {
  for (const Case& c : CASES) {
    const auto forms = KannadaForms::baseForms(c.word);
    const auto at = std::find(forms.begin(), forms.end(), c.base);
    const auto rival = c.rival ? std::find(forms.begin(), forms.end(), c.rival) : forms.end();
    if (at != forms.end() && at <= rival) continue;
    printf("FAIL: %s should give %s, first forms:", c.word, c.base);
    for (size_t i = 0; i < forms.size(); ++i) printf(" %s", forms[i].c_str());
    printf("\n");
    ++failures;
  }

  check(KannadaForms::isKannada("ಮನೆ"), "Kannada is recognised");
  check(!KannadaForms::isKannada("house"), "English is not Kannada");
  check(!KannadaForms::isKannada("मकान"), "Devanagari is not Kannada");
  check(!KannadaForms::isKannada(""), "an empty word is not Kannada");
  check(KannadaForms::withoutJoiners("ಮ\u200Cನೆ\u200D") == "ಮನೆ", "joiners are dropped");
  check(KannadaForms::baseForms("house").empty(), "no forms for English");
  check(KannadaForms::baseForms("ಮನೆx").empty(), "no forms for mixed text");
  check(KannadaForms::baseForms("ಮ").empty(), "no forms for one letter");

  // Damaged and very long words must not crash or run away.
  const std::string word = "ಹೋಗುತ್ತಿದ್ದರೆಂಬುದನ್ನು";
  for (size_t begin = 0; begin < word.size(); ++begin) {
    for (size_t end = begin; end <= word.size(); ++end) KannadaForms::baseForms(word.substr(begin, end - begin));
  }
  std::string longWord;
  for (int i = 0; i < 60; ++i) longWord += "ಗಳಲ್ಲಿ";
  check(KannadaForms::baseForms(longWord, 80).size() <= 80, "the limit holds");

  if (failures == 0) printf("All Kannada form tests passed\n");
  return failures == 0 ? 0 : 1;
}
