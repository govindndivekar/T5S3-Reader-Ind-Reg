#include "KannadaForms.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

// Endings change the vowel sign on the letter before them, so they are hard to match as Kannada text. The rules below
// work on a spelling with one ASCII character per sound instead: ಮನೆಯಲ್ಲಿ is "maneyalli".
namespace {

struct Sound {
  uint16_t letter;
  uint16_t sign;  // the vowel sign; 0 for consonants and for the vowel a, which has none
  char code;
};

constexpr Sound VOWELS[] = {{0x0C85, 0, 'a'},      {0x0C86, 0x0CBE, 'A'}, {0x0C87, 0x0CBF, 'i'}, {0x0C88, 0x0CC0, 'I'},
                            {0x0C89, 0x0CC1, 'u'}, {0x0C8A, 0x0CC2, 'U'}, {0x0C8B, 0x0CC3, 'R'}, {0x0CE0, 0x0CC4, 'q'},
                            {0x0C8E, 0x0CC6, 'e'}, {0x0C8F, 0x0CC7, 'E'}, {0x0C90, 0x0CC8, 'Y'}, {0x0C92, 0x0CCA, 'o'},
                            {0x0C93, 0x0CCB, 'O'}, {0x0C94, 0x0CCC, 'W'}};
constexpr Sound CONSONANTS[] = {
    {0x0C95, 0, 'k'}, {0x0C96, 0, 'K'}, {0x0C97, 0, 'g'}, {0x0C98, 0, 'G'}, {0x0C99, 0, '1'}, {0x0C9A, 0, 'c'},
    {0x0C9B, 0, 'C'}, {0x0C9C, 0, 'j'}, {0x0C9D, 0, 'J'}, {0x0C9E, 0, '2'}, {0x0C9F, 0, 'T'}, {0x0CA0, 0, 'Q'},
    {0x0CA1, 0, 'D'}, {0x0CA2, 0, 'X'}, {0x0CA3, 0, 'N'}, {0x0CA4, 0, 't'}, {0x0CA5, 0, '5'}, {0x0CA6, 0, 'd'},
    {0x0CA7, 0, '6'}, {0x0CA8, 0, 'n'}, {0x0CAA, 0, 'p'}, {0x0CAB, 0, 'f'}, {0x0CAC, 0, 'b'}, {0x0CAD, 0, 'B'},
    {0x0CAE, 0, 'm'}, {0x0CAF, 0, 'y'}, {0x0CB0, 0, 'r'}, {0x0CB1, 0, '3'}, {0x0CB2, 0, 'l'}, {0x0CB3, 0, 'L'},
    {0x0CB5, 0, 'v'}, {0x0CB6, 0, 'z'}, {0x0CB7, 0, 'S'}, {0x0CB8, 0, 's'}, {0x0CB9, 0, 'h'}, {0x0CDE, 0, '4'}};
constexpr uint16_t ANUSVARA = 0x0C82;  // 'M'
constexpr uint16_t VISARGA = 0x0C83;   // ':'
constexpr uint16_t VIRAMA = 0x0CCD;

bool isVowel(const char c) { return c != '\0' && strchr("aAiIuURqeEYoOW", c) != nullptr; }

bool endsWith(const std::string& word, const std::string& ending) {
  return word.size() >= ending.size() && word.compare(word.size() - ending.size(), ending.size(), ending) == 0;
}

// Every Kannada letter takes three bytes in UTF-8. Returns 0 for anything else.
uint16_t letterAt(const std::string& text, const size_t i) {
  if (i + 3 > text.size() || static_cast<uint8_t>(text[i]) != 0xE0) return 0;
  const uint16_t cp = ((text[i + 1] & 0x3F) << 6) | (text[i + 2] & 0x3F);
  return cp >= 0x0C80 && cp <= 0x0CFF ? cp : 0;
}

void appendLetter(const uint16_t cp, std::string& out) {
  out += static_cast<char>(0xE0);
  out += static_cast<char>(0x80 | (cp >> 6));
  out += static_cast<char>(0x80 | (cp & 0x3F));
}

// Empty if the word has anything but Kannada letters.
std::string toSounds(const std::string& word) {
  std::string out;
  for (size_t i = 0; i < word.size(); i += 3) {
    const uint16_t cp = letterAt(word, i);
    if (cp == 0) return "";
    if (cp == ANUSVARA || cp == VISARGA) {
      out += cp == ANUSVARA ? 'M' : ':';
      continue;
    }
    const auto* vowel =
        std::find_if(std::begin(VOWELS), std::end(VOWELS), [cp](const Sound& s) { return s.letter == cp; });
    if (vowel != std::end(VOWELS)) {
      out += vowel->code;
      continue;
    }
    const auto* consonant =
        std::find_if(std::begin(CONSONANTS), std::end(CONSONANTS), [cp](const Sound& s) { return s.letter == cp; });
    if (consonant == std::end(CONSONANTS)) return "";
    out += consonant->code;
    const uint16_t next = letterAt(word, i + 3);
    const auto* sign = std::find_if(std::begin(VOWELS), std::end(VOWELS),
                                    [next](const Sound& s) { return s.sign != 0 && s.sign == next; });
    if (next == VIRAMA) {
      i += 3;
    } else if (sign != std::end(VOWELS)) {
      out += sign->code;
      i += 3;
    } else {
      out += 'a';
    }
  }
  return out;
}

std::string toKannada(const std::string& sounds) {
  std::string out;
  bool openConsonant = false;  // the last letter still needs a vowel sign or a virama
  for (const char c : sounds) {
    const auto* vowel = std::find_if(std::begin(VOWELS), std::end(VOWELS), [c](const Sound& s) { return s.code == c; });
    if (vowel != std::end(VOWELS)) {
      const uint16_t cp = openConsonant ? vowel->sign : vowel->letter;
      if (cp != 0) appendLetter(cp, out);
      openConsonant = false;
      continue;
    }
    if (openConsonant) appendLetter(VIRAMA, out);
    openConsonant = false;
    if (c == 'M' || c == ':') {
      appendLetter(c == 'M' ? ANUSVARA : VISARGA, out);
      continue;
    }
    const auto* consonant =
        std::find_if(std::begin(CONSONANTS), std::end(CONSONANTS), [c](const Sound& s) { return s.code == c; });
    if (consonant == std::end(CONSONANTS)) return "";
    appendLetter(consonant->letter, out);
    openConsonant = true;
  }
  if (openConsonant) appendLetter(VIRAMA, out);
  return out;
}

struct Pair {
  const char* from;
  const char* to;
};

// Whole words that no rule covers.
constexpr Pair IRREGULAR[] = {
    {"nanna", "nAnu"},    {"nana", "nAnu"},      {"namma", "nAvu"},    {"nama", "nAvu"},      {"ninna", "nInu"},
    {"nina", "nInu"},     {"nimma", "nIvu"},     {"nima", "nIvu"},     {"tanna", "tAnu"},     {"tana", "tAnu"},
    {"tamma", "tAvu"},    {"tama", "tAvu"},      {"nannannu", "nAnu"}, {"nammannu", "nAvu"},  {"ninnannu", "nInu"},
    {"nimmannu", "nIvu"}, {"tannannu", "tAnu"},  {"tammannu", "tAvu"}, {"yAva", "yAvudu"},    {"makkaLu", "magu"},
    {"makkaLa", "magu"},  {"makkaLige", "magu"}, {"makkaL", "magu"},   {"hiMdina", "hiMde"},  {"muMdina", "muMde"},
    {"baMtu", "baru"},    {"Ayitu", "Agu"},      {"Aytu", "Agu"},      {"hOyitu", "hOgu"},    {"hOytu", "hOgu"},
    {"nanage", "nAnu"},   {"namage", "nAvu"},    {"ninage", "nInu"},   {"nimage", "nIvu"},    {"tanage", "tAnu"},
    {"tamage", "tAvu"},   {"ittu", "iru"},       {"ide", "iru"},       {"ive", "iru"},        {"illade", "illa"},
    {"emba", "ennu"},     {"eMba", "ennu"},      {"eMbudu", "ennu"},   {"beLigge", "beLagu"}, {"bagge", "bage"},
    {"illE", "illi"},     {"allE", "alli"},      {"ellE", "elli"},     {"illige", "illi"},    {"allige", "alli"},
    {"ellige", "elli"},   {"illU", "illi"},      {"allU", "alli"},     {"ellU", "elli"},      {"adara", "adu"},
    {"idara", "idu"},     {"adaralli", "adu"},   {"idaralli", "idu"},  {"adariMda", "adu"},   {"idariMda", "idu"},
    {"adakke", "adu"},    {"idakke", "idu"}};

// Verbs whose past stem is not made by adding -id- or -d-.
constexpr Pair PAST_STEMS[] = {
    {"biTT", "biDu"},  {"koTT", "koDu"},  {"paTT", "paDu"},  {"iTT", "iDu"},       {"uTT", "uDu"},
    {"neTT", "neDu"},  {"suTT", "suDu"},  {"keTT", "keDu"},  {"toTT", "toDu"},     {"horaT", "horaDu"},
    {"hOd", "hOgu"},   {"Ad", "Agu"},     {"baMd", "baru"},  {"taMd", "taru"},     {"niMt", "nillu"},
    {"koMD", "koLLu"}, {"kaMD", "kANu"},  {"uMD", "uNNu"},   {"tiMd", "tinnu"},    {"eMd", "ennu"},
    {"aMd", "annu"},   {"koMd", "kollu"}, {"saMd", "sallu"}, {"idd", "iru"},       {"bidd", "bILu"},
    {"edd", "ELu"},    {"gedd", "gellu"}, {"kadd", "kadi"},  {"sOt", "sOlu"},      {"satt", "sAyu"},
    {"hott", "horu"},  {"hett", "heru"},  {"att", "aLu"},    {"nakk", "nagu"},     {"sikk", "sigu"},
    {"hokk", "hogu"},  {"miMd", "mIyu"},  {"beMd", "bEyu"},  {"noMd", "nOyu"},     {"uLid", "uLi"},
    {"maret", "mare"}, {"arit", "ari"},   {"kalit", "kali"}, {"kuLit", "kuLLiru"}, {"baret", "bare"}};

// What follows a past stem: he did, she did, they did, that did, if it did, though it did, and so on.
constexpr const char* PAST_TAILS[] = {
    "a",   "anu", "aLu",    "aru",    "avu",      "e",      "evu",   "uvu",     "iri",  "are", "arU", "Aga",
    "u",   "udu", "udannu", "udakke", "udariMda", "ariMda", "Ane",   "ALe",     "Are",  "Ene", "Eve", "Iri",
    "Iya", "ide", "ive",    "aMte",   "avanu",    "avaLu",  "avaru", "avarige", "alli", "ina"};

// Endings that start with a vowel. The word before them has lost its final u, or is held apart by a y or v.
constexpr const char* NOUN_ENDINGS[] = {
    "annu",  "anna",   "ige",    "igAgi",   "igiMta", "iMda",  "iMdale",   "inda",     "a",
    "ina",   "inaMte", "inaMta", "inalli",  "iniMda", "alli",  "alliya",   "Agi",      "Ada",
    "Agide", "Agidda", "Agiddu", "Agiruva", "Ayitu",  "Aguva", "Agiddare", "Adare",    "Aguttade",
    "illa",  "illada", "illade", "uLLa",    "avaru",  "avara", "avarige",  "avaralli", "avarannu"};
constexpr const char* VERB_ENDINGS[] = {
    "uttAne",    "uttALe",   "uttAre",   "uttade",    "uttave",     "uttEne",     "uttEve",   "uttIri",  "uttIya",
    "uttIye",    "utta",     "uttA",     "uttale",    "uttalE",     "uttittu",    "uttide",   "uttive",  "uva",
    "uvudu",     "uvudannu", "uvudakke", "uvudilla",  "uvudariMda", "uvudakkAgi", "uvaru",    "uvanu",   "uvaLu",
    "uvavaru",   "uvavanu",  "uvavara",  "uvavarige", "uvAga",      "uvaMte",     "uvaMtaha", "uvaSTu",  "uvudaralli",
    "uvadu",     "uvadilla", "uvadakke", "uvadannu",  "alu",        "ali",        "alE",      "alAgi",   "alAgide",
    "alAyitu",   "alilla",   "alikke",   "alArada",   "alAgadu",    "abEku",      "abEkAda",  "abEkAgi", "abEkAyitu",
    "abEkAgide", "abEkeMdu", "abahudu",  "abahudAda", "abAradu",    "abEDa",      "ade",      "adu",     "adiddare",
    "adidda",    "ONa",      "iri",      "ire",       "isu",        "ike",        "Otta"};
constexpr const char* PARTICLES[] = {
    "U",      "E",    "O",      "A",      "e",      "o",       "EnO",       "Enu",     "alla",   "allave",
    "allavE", "ella", "ellA",   "oMdu",   "obba",   "aSTu",    "aSTE",      "aMte",    "aMteyE", "aMtU",
    "aMtaha", "aM5a", "eMdu",   "eMdU",   "eMba",   "eMbudu",  "eMbudannu", "eMbudE",  "eMbudu", "eMbuvudu",
    "eMdare", "eMdE", "eMdaru", "eMdanu", "eMdaLu", "eMbaMte", "oLage",     "oLagina", "oLakke", "oDane",
    "oMdige", "AcE",  "ittu",   "idda",   "iddare", "iruva"};

// Endings that come straight after the whole word.
constexpr Pair PLAIN[] = {
    {"gaLu", ""},      {"gaLa", ""},      {"gaLannu", ""},   {"gaLige", ""},  {"gaLiMda", ""},  {"gaLalli", ""},
    {"gaLU", ""},      {"gaLE", ""},      {"gaLalliya", ""}, {"gaLAgi", ""},  {"gaLAda", ""},   {"gaL", ""},
    {"daralli", "du"}, {"dariMda", "du"}, {"darannu", "du"}, {"dara", "du"},  {"dakke", "du"},  {"kke", ""},
    {"kkAgi", ""},     {"kkiMta", ""},    {"kkU", ""},       {"kkE", ""},     {"rige", "ru"},   {"rigU", "ru"},
    {"ge", ""},        {"gAgi", ""},      {"giMta", ""},     {"gU", ""},      {"gE", ""},       {"nannu", ""},
    {"nige", ""},      {"niMda", ""},     {"nalli", ""},     {"nAgi", ""},    {"nAda", ""},     {"na", ""},
    {"nu", ""},        {"Lannu", ""},     {"Lige", ""},      {"Lu", ""},      {"La", ""},       {"rannu", ""},
    {"rannu", "ru"},   {"rige", ""},      {"riMda", ""},     {"riMda", "ru"}, {"ralli", ""},    {"ralli", "ru"},
    {"rAgi", ""},      {"rAda", ""},      {"ru", ""},        {"ra", ""},      {"ra", "ru"},     {"Mdiru", ""},
    {"Mdira", ""},     {"Mdirige", ""},   {"Mdirannu", ""},  {"dalli", ""},   {"dalliya", ""},  {"dallina", ""},
    {"diMda", ""},     {"diMdale", ""},   {"da", ""},        {"vu", ""},      {"yu", ""},       {"neya", ""},
    {"mADu", ""},      {"paDu", ""},      {"iru", "u"},      {"iru", "i"},    {"iru", "a"},     {"koLLu", ""},
    {"biDu", ""},      {"hOgu", ""},      {"hAku", ""},      {"koDu", ""},    {"toDagu", "alu"}};

// Before -ige a word can end in i or u, and u is likelier: ಊರಿಗೆ is from ಊರು. These common words end in i.
constexpr const char* NOUNS_IN_I[] = {"bAyi", "ajji", "bAri",  "badi", "huDugi",
                                      "gALi", "dAri", "taMgi", "sAri", "sari"};

constexpr int MAX_COST = 6;
constexpr size_t MAX_SEEN = 1500;

class Search {
 public:
  Search(const std::string& word, const size_t limit) : limit(limit) { add(word, 0); }

  std::vector<std::string> run() {
    std::vector<std::string> forms;
    for (int cost = 0; cost <= MAX_COST; ++cost) {
      // Verb endings are long and distinct, so they come before the others. Then longer words first: the less a rule
      // has cut off, the likelier the result.
      std::stable_sort(levels[cost].begin(), levels[cost].end(), [](const Candidate& a, const Candidate& b) {
        return a.rank != b.rank ? a.rank > b.rank : a.word.size() > b.word.size();
      });
      for (size_t i = 0; i < levels[cost].size(); ++i) {
        const std::string word = levels[cost][i].word;
        if (cost > 0 && isWordEnd(word.back())) forms.push_back(word);
        if (forms.size() >= limit) return forms;
        expand(word, cost);
      }
    }
    return forms;
  }

 private:
  enum Rank { OTHER, VERB, SURE };
  struct Candidate {
    std::string word;
    Rank rank;
  };

  static bool isWordEnd(const char c) { return isVowel(c) || c == 'M'; }

  void add(const std::string& word, const int cost, const Rank rank = OTHER) {
    if (cost > MAX_COST || word.size() < 2 || seen.size() >= MAX_SEEN) return;
    if (!isWordEnd(word.back()) && word.back() != 'L') return;
    if (std::find(seen.begin(), seen.end(), word) != seen.end()) return;
    seen.push_back(word);
    levels[cost].push_back({word, rank});
  }

  static bool cut(const std::string& word, const std::string& ending, std::string& rest) {
    if (word.size() < ending.size() + 2 || !endsWith(word, ending)) return false;
    rest = word.substr(0, word.size() - ending.size());
    return true;
  }

  // Undoes the join of a word with an ending that starts with a vowel.
  void addJoined(const std::string& rest, const int cost, const bool anyVowel, const Rank rank = OTHER) {
    const size_t n = rest.size();
    if (isVowel(rest[n - 1])) return;
    if ((rest[n - 1] == 'y' || rest[n - 1] == 'v') && n > 2 && isVowel(rest[n - 2])) {
      add(rest.substr(0, n - 1), cost, rank);
      add(rest + "u", cost + 2);
      return;
    }
    add(rest + "u", cost, rank);
    if (!anyVowel) return;
    for (const char* vowel : {"a", "e", "i"}) add(rest + vowel, cost + 1);
  }

  void expand(const std::string& word, const int cost) {
    for (const Pair& pair : IRREGULAR) {
      if (word == pair.from) {
        add(pair.to, cost + 1);
        return;
      }
    }
    std::string rest;
    for (const char* ending : {"ge", "gU", "gAgi"}) {
      if (!cut(word, ending, rest)) continue;
      const bool known =
          std::any_of(std::begin(NOUNS_IN_I), std::end(NOUNS_IN_I), [&](const char* n) { return rest == n; });
      if (known) add(rest, cost + 1, SURE);
    }
    for (const char* ending : NOUN_ENDINGS) {
      if (cut(word, ending, rest)) addJoined(rest, cost + 1, false);
    }
    for (const Pair& pair : PLAIN) {
      if (!cut(word, pair.from, rest)) continue;
      const bool insidePlural = pair.from[0] == 'L' && endsWith(rest, "ga");  // the L of -gaLu
      if (!insidePlural) add(rest + pair.to, cost + 1);
    }
    for (const char* ending : VERB_ENDINGS) {
      if (cut(word, ending, rest)) addJoined(rest, cost + 1, false, VERB);
    }
    for (const char* ending : PARTICLES) {
      if (cut(word, ending, rest)) addJoined(rest, cost + 1, true);
    }
    expandPast(word, cost + 1);
    if (cut(word, "iru", rest)) addPastStems(rest, cost + 1);
    // ಮಾಡದ is from ಮಾಡು, but ಕಾಲದ is far more often ಕಾಲ than ಕಾಲು.
    if (cut(word, "ada", rest) || cut(word, "adaMte", rest)) addJoined(rest, cost + 2, false);
    // ಮಾಡಿ, ಮಾಡಿತು
    if (cut(word, "itu", rest)) addJoined(rest, cost + 1, false, VERB);
    if (cut(word, "i", rest)) addJoined(rest, cost + 2, false);
    if (cut(word, "yitu", rest) || cut(word, "du", rest)) add(rest, cost + 1);
    if (cut(word, "isi", rest)) add(rest + "u", cost + 2);
  }

  void addPastStems(const std::string& stem, const int cost) {
    for (const Pair& pair : PAST_STEMS) {
      if (!endsWith(stem, pair.from)) continue;
      const std::string before = stem.substr(0, stem.size() - strlen(pair.from));
      if (before.empty() || isVowel(before.back())) add(before + pair.to, cost, SURE);
      // The second verb of a pair, as in ಮಾಡಿಕೊಂಡು and ಹೇಳಿಬಿಟ್ಟರು.
      if (before.size() <= 2 || !isVowel(before.back())) continue;
      if (before.back() == 'i') add(before.substr(0, before.size() - 1) + "u", cost, SURE);
      add(before, cost, SURE);
    }
  }

  void expandPast(const std::string& word, const int cost) {
    std::string stem;
    for (const char* tail : PAST_TAILS) {
      if (!endsWith(word, tail)) continue;
      stem = word.substr(0, word.size() - strlen(tail));
      addPastStems(stem, cost);
      std::string rest;
      if (cut(stem, "idd", rest) && !isVowel(rest.back())) {
        addPastStems(rest, cost);
        for (const char* vowel : {"u", "i", "a"}) add(rest + vowel, cost, VERB);
      }
      if (cut(stem, "id", rest) && !isVowel(rest.back())) add(rest + "u", cost, VERB);
      if (cut(stem, "d", rest) && (rest.back() == 'i' || rest.back() == 'e')) add(rest, cost, VERB);
    }
  }

  const size_t limit;
  std::vector<Candidate> levels[MAX_COST + 1];
  std::vector<std::string> seen;
};

}  // namespace

bool KannadaForms::isKannada(const std::string& word) { return letterAt(word, 0) != 0; }

std::string KannadaForms::withoutJoiners(const std::string& word) {
  std::string out;
  for (size_t i = 0; i < word.size(); ++i) {
    if (word.compare(i, 3, "\u200C") == 0 || word.compare(i, 3, "\u200D") == 0) {
      i += 2;
    } else {
      out += word[i];
    }
  }
  return out;
}

std::vector<std::string> KannadaForms::baseForms(const std::string& word, const size_t limit) {
  const std::string sounds = toSounds(word);
  if (sounds.size() < 3) return {};
  std::vector<std::string> forms = Search(sounds, limit).run();
  for (std::string& form : forms) form = toKannada(form);
  return forms;
}
