#include "StarDict.h"

#include <Logging.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "DefinitionText.h"
#include "DictZip.h"

namespace {

constexpr uint32_t SAMPLE_INTERVAL = 128;
constexpr uint32_t SAMPLES_MAGIC = 0x31504D53;  // "SMP1"
constexpr size_t MAX_WORD_BYTES = 256;          // the format's own limit, with the terminator
constexpr size_t READ_CHUNK = 4096;
constexpr uint32_t MAX_DEFINITION_BYTES = 48 * 1024;

struct SamplesHeader {
  uint32_t magic;
  uint32_t interval;
  uint32_t sourceSize;
  uint32_t sampleCount;
};

uint32_t readBe32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

// The order of StarDict word lists: ASCII letters compare without case, other bytes by value.
int compareWords(const char* a, const char* b) {
  const auto lower = [](const char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : static_cast<unsigned char>(c); };
  while (*a && lower(*a) == lower(*b)) {
    ++a;
    ++b;
  }
  return lower(*a) - lower(*b);
}

bool readSamplesHeader(HalFile& file, const uint32_t sourceSize, SamplesHeader& header) {
  return file.read(&header, sizeof(header)) == static_cast<int>(sizeof(header)) && header.magic == SAMPLES_MAGIC &&
         header.interval == SAMPLE_INTERVAL && header.sourceSize == sourceSize && header.sampleCount > 0;
}

}  // namespace

bool StarDict::open(const std::string& path) {
  basePath.clear();
  fieldTypes.clear();
  name.clear();
  if (!Storage.exists((path + ".idx").c_str())) return false;
  compressed = !Storage.exists((path + ".dict").c_str());
  if (compressed && !Storage.exists((path + ".dict.dz").c_str())) return false;
  hasSynonyms = Storage.exists((path + ".syn").c_str());

  const std::string ifoPath = path + ".ifo";
  if (Storage.exists(ifoPath.c_str())) {
    std::string info = std::string("\n") + Storage.readFile(ifoPath.c_str()).c_str();
    info.erase(std::remove(info.begin(), info.end(), '\r'), info.end());
    const auto value = [&info](const char* key) {
      const size_t at = info.find(std::string("\n") + key + "=");
      if (at == std::string::npos) return std::string();
      const size_t begin = at + strlen(key) + 2;
      return info.substr(begin, info.find('\n', begin) - begin);
    };
    if (value("idxoffsetbits") == "64") {
      LOG_ERR("DICT", "%s has 64-bit offsets, which are not supported", path.c_str());
      return false;
    }
    fieldTypes = value("sametypesequence");
    name = value("bookname");
  }
  basePath = path;
  return true;
}

bool StarDict::samplesAreStale(const char* extension, const char* sampleExtension) const {
  HalFile source;
  HalFile samples;
  SamplesHeader header;
  if (!Storage.openFileForRead("DICT", basePath + extension, source)) return false;
  const std::string samplesPath = basePath + sampleExtension;
  return !Storage.exists(samplesPath.c_str()) || !Storage.openFileForRead("DICT", samplesPath, samples) ||
         !readSamplesHeader(samples, source.fileSize(), header);
}

bool StarDict::needsIndex() const {
  return samplesAreStale(".idx", ".qidx") || (hasSynonyms && samplesAreStale(".syn", ".sidx"));
}

bool StarDict::buildIndex(const std::function<void()>& yield) const {
  if (samplesAreStale(".idx", ".qidx") && !buildSamples(".idx", ".qidx", 8, yield)) return false;
  return !hasSynonyms || !samplesAreStale(".syn", ".sidx") || buildSamples(".syn", ".sidx", 4, yield);
}

bool StarDict::buildSamples(const char* extension, const char* sampleExtension, const uint32_t suffixBytes,
                            const std::function<void()>& yield) const {
  HalFile source;
  if (!Storage.openFileForRead("DICT", basePath + extension, source)) return false;
  const uint32_t size = source.fileSize();

  std::vector<uint32_t> offsets;
  std::vector<uint8_t> chunk(READ_CHUNK);
  uint32_t entries = 0;
  uint32_t suffixLeft = 0;
  bool atEntryStart = true;
  for (uint32_t position = 0; position < size;) {
    const int count = source.read(chunk.data(), chunk.size());
    if (count <= 0) return false;
    for (int i = 0; i < count; ++i) {
      if (atEntryStart) {
        if (entries++ % SAMPLE_INTERVAL == 0) offsets.push_back(position + i);
        atEntryStart = false;
      }
      if (suffixLeft > 0) {
        atEntryStart = --suffixLeft == 0;
      } else if (chunk[i] == 0) {
        suffixLeft = suffixBytes;
      }
    }
    position += count;
    if (yield) yield();
  }
  if (offsets.empty()) return false;

  const std::string samplesPath = basePath + sampleExtension;
  const SamplesHeader header{SAMPLES_MAGIC, SAMPLE_INTERVAL, size, static_cast<uint32_t>(offsets.size())};
  const size_t offsetBytes = offsets.size() * sizeof(uint32_t);
  HalFile out;
  if (!Storage.openFileForWrite("DICT", samplesPath, out)) return false;
  const bool written =
      out.write(&header, sizeof(header)) == sizeof(header) && out.write(offsets.data(), offsetBytes) == offsetBytes;
  out.close();
  if (!written) Storage.remove(samplesPath.c_str());
  return written;
}

bool StarDict::openList(const char* extension, const char* sampleExtension, const uint32_t suffixBytes,
                        WordList& list) const {
  if (!Storage.openFileForRead("DICT", basePath + extension, list.file)) return false;
  if (!Storage.openFileForRead("DICT", basePath + sampleExtension, list.samples)) return false;
  list.fileSize = list.file.fileSize();
  list.suffixBytes = suffixBytes;
  SamplesHeader header;
  if (!readSamplesHeader(list.samples, list.fileSize, header)) return false;
  list.sampleCount = header.sampleCount;
  return true;
}

bool StarDict::readSampleOffset(WordList& list, const uint32_t index, uint32_t& offset) {
  return list.samples.seekSet(sizeof(SamplesHeader) + index * sizeof(uint32_t)) &&
         list.samples.read(&offset, sizeof(offset)) == static_cast<int>(sizeof(offset));
}

bool StarDict::readSampleWord(WordList& list, const uint32_t index, std::string& word) {
  const auto known = list.sampleWords.find(index);
  if (known != list.sampleWords.end()) {
    word = known->second;
    return true;
  }
  uint32_t offset;
  char buffer[MAX_WORD_BYTES + 1] = {};
  if (!readSampleOffset(list, index, offset) || !list.file.seekSet(offset) ||
      list.file.read(buffer, std::min<uint32_t>(MAX_WORD_BYTES, list.fileSize - offset)) <= 0) {
    return false;
  }
  word = buffer;
  list.sampleWords[index] = word;
  return true;
}

bool StarDict::visitFrom(WordList& list, const uint32_t sample, const Visitor& visit) {
  uint32_t position;
  if (!readSampleOffset(list, sample, position) || !list.file.seekSet(position)) return false;

  // One entry always fits, so each pass either visits an entry or reaches the end of the file.
  std::vector<char> buffer(READ_CHUNK);
  size_t filled = 0;
  while (true) {
    const size_t wanted = std::min<size_t>(buffer.size() - filled, list.fileSize - position);
    if (wanted > 0 && list.file.read(buffer.data() + filled, wanted) != static_cast<int>(wanted)) return false;
    position += wanted;
    filled += wanted;

    size_t used = 0;
    while (used < filled) {
      const auto* end = static_cast<const char*>(memchr(buffer.data() + used, 0, filled - used));
      if (!end || end + 1 + list.suffixBytes > buffer.data() + filled) break;
      if (!visit(buffer.data() + used, reinterpret_cast<const uint8_t*>(end + 1))) return true;
      used = end + 1 + list.suffixBytes - buffer.data();
    }
    if (used == 0) return filled == 0;  // anything left over is a damaged entry
    memmove(buffer.data(), buffer.data() + used, filled - used);
    filled -= used;
  }
}

bool StarDict::visitMatches(WordList& list, const std::string& word, const Visitor& onMatch) {
  // Find the last sample whose word sorts before the target. Equal words can start before a sample that matches.
  uint32_t low = 0;
  uint32_t high = list.sampleCount - 1;
  while (low < high) {
    const uint32_t middle = (low + high + 1) / 2;
    std::string sampleWord;
    if (!readSampleWord(list, middle, sampleWord)) return false;
    if (compareWords(sampleWord.c_str(), word.c_str()) < 0) {
      low = middle;
    } else {
      high = middle - 1;
    }
  }
  return visitFrom(list, low, [&](const char* entryWord, const uint8_t* suffix) {
    const int order = compareWords(entryWord, word.c_str());
    return order < 0 || (order == 0 && onMatch(entryWord, suffix));
  });
}

bool StarDict::findFirst(const std::vector<std::string>& candidates, size_t& found, std::vector<Entry>& out) const {
  found = candidates.size();
  if (basePath.empty()) return false;
  WordList words;
  WordList synonyms;
  if (!openList(".idx", ".qidx", 8, words)) return false;
  if (hasSynonyms && !openList(".syn", ".sidx", 4, synonyms)) return false;
  for (size_t i = 0; i < candidates.size(); ++i) {
    if (candidates[i].empty()) continue;
    if (!find(words, hasSynonyms ? &synonyms : nullptr, candidates[i], out)) return false;
    if (!out.empty()) {
      found = i;
      return true;
    }
  }
  return true;
}

bool StarDict::find(WordList& words, WordList* synonyms, const std::string& word, std::vector<Entry>& out) {
  const auto add = [&out](const char* headword, const uint8_t* suffix) {
    Entry entry{headword, readBe32(suffix), readBe32(suffix + 4)};
    const bool known = std::any_of(out.begin(), out.end(), [&entry](const Entry& other) {
      return other.offset == entry.offset && other.size == entry.size;
    });
    if (!known) out.push_back(std::move(entry));
    return true;
  };

  if (!visitMatches(words, word, add)) return false;
  if (!synonyms) return true;

  std::vector<uint32_t> ordinals;
  if (!visitMatches(*synonyms, word, [&ordinals](const char*, const uint8_t* suffix) {
        ordinals.push_back(readBe32(suffix));
        return true;
      })) {
    return false;
  }
  for (const uint32_t ordinal : ordinals) {
    if (ordinal / SAMPLE_INTERVAL >= words.sampleCount) continue;
    uint32_t skip = ordinal % SAMPLE_INTERVAL;
    if (!visitFrom(words, ordinal / SAMPLE_INTERVAL, [&](const char* headword, const uint8_t* suffix) {
          if (skip-- > 0) return true;
          add(headword, suffix);
          return false;
        })) {
      return false;
    }
  }
  return true;
}

bool StarDict::readRaw(const Entry& entry, std::string& out) const {
  const uint32_t size = std::min(entry.size, MAX_DEFINITION_BYTES);
  out.assign(size, '\0');
  if (size == 0) return true;
  HalFile file;
  if (!Storage.openFileForRead("DICT", basePath + (compressed ? ".dict.dz" : ".dict"), file)) return false;
  if (compressed) return DictZip::read(file, entry.offset, reinterpret_cast<uint8_t*>(&out[0]), size);
  return file.seekSet(entry.offset) && file.read(&out[0], size) == static_cast<int>(size);
}

bool StarDict::readDefinition(const Entry& entry, std::string& out) const {
  std::string raw;
  if (!readRaw(entry, raw)) return false;

  // The data is a list of fields. Text fields end with a zero byte, binary ones start with their size. If the .ifo file
  // gives the types, the last field runs to the end of the data. Otherwise each field starts with its type.
  size_t position = 0;
  for (size_t i = 0; position < raw.size() && (fieldTypes.empty() || i < fieldTypes.size()); ++i) {
    const char type = fieldTypes.empty() ? raw[position++] : fieldTypes[i];
    const bool last = !fieldTypes.empty() && i + 1 == fieldTypes.size();
    size_t end = raw.size();
    if (type >= 'A' && type <= 'Z') {
      if (last || position + 4 > raw.size()) break;
      const uint32_t size = readBe32(reinterpret_cast<const uint8_t*>(raw.data() + position));
      if (size > raw.size() - position - 4) break;
      position += 4 + size;
      continue;
    }
    if (!last) end = std::min(raw.find('\0', position), raw.size());
    const std::string field = raw.substr(position, end - position);
    DefinitionText::append(field, type == 'h' || type == 'x' || type == 'g', HEADING, out);
    position = end + 1;
  }
  return true;
}
