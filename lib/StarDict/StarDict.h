#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

// Reads one StarDict dictionary from the SD card: <base>.idx (uncompressed), <base>.dict or <base>.dict.dz, and an
// optional <base>.syn with irregular forms and alternate spellings.
//
// The word lists are too big for memory, so the first use writes a small file next to each one (.qidx and .sidx) with
// the position of every SAMPLE_INTERVAL-th entry. A lookup searches those positions, then reads one stretch of the
// list.
class StarDict {
 public:
  struct Entry {
    std::string headword;
    uint32_t offset;
    uint32_t size;
  };

  // basePath is the path of the .idx file without its extension.
  bool open(const std::string& basePath);

  bool needsIndex() const;
  bool buildIndex(const std::function<void()>& yield = nullptr) const;

  // Looks for the words in turn and stops at the first with entries. found gets its position, or words.size().
  // out gets every entry filed under that word, then those its .syn records point to. ASCII case is ignored.
  // Returns false if the dictionary could not be read.
  bool findFirst(const std::vector<std::string>& words, size_t& found, std::vector<Entry>& out) const;

  // The name the dictionary gives itself, with any credit it asks for. Empty if it has none.
  const std::string& getName() const { return name; }

  // Reads a definition as lines of plain text. Lines that start with HEADING are headings.
  bool readDefinition(const Entry& entry, std::string& out) const;

  static constexpr char HEADING = '\x01';

 private:
  struct WordList {
    HalFile file;
    HalFile samples;
    uint32_t fileSize = 0;
    uint32_t sampleCount = 0;
    uint32_t suffixBytes = 0;
    std::map<uint32_t, std::string> sampleWords;  // those read so far; every search starts with the same few
  };
  using Visitor = std::function<bool(const char* word, const uint8_t* suffix)>;

  static bool find(WordList& words, WordList* synonyms, const std::string& word, std::vector<Entry>& out);
  bool openList(const char* extension, const char* sampleExtension, uint32_t suffixBytes, WordList& list) const;
  static bool readSampleWord(WordList& list, uint32_t index, std::string& word);
  static bool readSampleOffset(WordList& list, uint32_t index, uint32_t& offset);
  // Calls visit for each entry from the given sample on, until it returns false.
  static bool visitFrom(WordList& list, uint32_t sample, const Visitor& visit);
  static bool visitMatches(WordList& list, const std::string& word, const Visitor& onMatch);
  bool buildSamples(const char* extension, const char* sampleExtension, uint32_t suffixBytes,
                    const std::function<void()>& yield) const;
  bool samplesAreStale(const char* extension, const char* sampleExtension) const;
  bool readRaw(const Entry& entry, std::string& out) const;

  std::string basePath;
  std::string name;
  std::string fieldTypes;  // sametypesequence from the .ifo file; empty if each field names its own type
  bool hasSynonyms = false;
  bool compressed = false;
};
