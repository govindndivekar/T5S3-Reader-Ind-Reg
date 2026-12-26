#include "DefinitionText.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

void appendUtf8(const uint32_t cp, std::string& out) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Decodes the entity after an ampersand at position at. Returns the position after it, or at if it is not an entity.
size_t decodeEntity(const std::string& text, const size_t at, std::string& out) {
  const size_t end = text.find(';', at);
  if (end == std::string::npos || end - at > 9 || end - at < 3) return at;
  const std::string name = text.substr(at + 1, end - at - 1);
  if (name[0] == '#') {
    const bool hex = name[1] == 'x' || name[1] == 'X';
    const uint32_t cp = strtoul(name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
    if (cp == 0 || cp > 0x10FFFF) return at;
    appendUtf8(cp, out);
    return end + 1;
  }
  static constexpr struct {
    const char* name;
    const char* text;
  } NAMED[] = {{"amp", "&"},   {"lt", "<"},    {"gt", ">"},    {"quot", "\""},  {"apos", "'"},
               {"nbsp", " "},  {"ndash", "–"}, {"mdash", "—"}, {"hellip", "…"}, {"lsquo", "‘"},
               {"rsquo", "’"}, {"ldquo", "“"}, {"rdquo", "”"}, {"middot", "·"}, {"bull", "•"}};
  for (const auto& entity : NAMED) {
    if (name == entity.name) {
      out += entity.text;
      return end + 1;
    }
  }
  return at;
}

class Lines {
 public:
  Lines(std::string& out, const char headingMark) : out(out), headingMark(headingMark) {}

  void breakLine() {
    while (!line.empty() && line.back() == ' ') line.pop_back();
    if (!line.empty()) {
      if (!out.empty()) out += '\n';
      if (heading) out += headingMark;
      out += line;
    }
    line.clear();
  }
  void space() {
    if (!line.empty() && line.back() != ' ') line += ' ';
  }

  std::string line;
  bool heading = false;

 private:
  std::string& out;
  const char headingMark;
};

bool isBlockTag(const std::string& name) {
  static constexpr const char* TAGS[] = {"p",  "div", "br", "li", "ol",    "ul",  "dl",         "dt", "dd",
                                         "tr", "hr",  "k",  "ar", "table", "pre", "blockquote", "def"};
  for (const char* tag : TAGS) {
    if (name == tag) return true;
  }
  return false;
}

}  // namespace

void DefinitionText::append(const std::string& definition, const bool markup, const char headingMark,
                            std::string& out) {
  Lines lines(out, headingMark);
  std::vector<int> lists;  // next number of each open list; -1 for bullets
  const char* hidden = nullptr;

  for (size_t i = 0; i < definition.size();) {
    const char c = definition[i];
    if (markup && c == '<') {
      const size_t end = definition.find('>', i);
      if (end == std::string::npos) break;
      const bool closing = definition[i + 1] == '/';
      std::string name;
      for (size_t j = i + (closing ? 2 : 1); j < end && isalnum(static_cast<unsigned char>(definition[j])); ++j) {
        name += static_cast<char>(tolower(definition[j]));
      }
      i = end + 1;

      if (hidden) {
        if (closing && name == hidden) hidden = nullptr;
        continue;
      }
      if (!closing && (name == "style" || name == "script")) {
        hidden = name == "style" ? "style" : "script";
        continue;
      }
      if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
        lines.breakLine();
        lines.heading = !closing;
        continue;
      }
      if (isBlockTag(name)) lines.breakLine();
      if (name == "ol" || name == "ul") {
        if (!closing) {
          lists.push_back(name == "ol" ? 1 : -1);
        } else if (!lists.empty()) {
          lists.pop_back();
        }
      } else if (name == "li" && !closing) {
        const bool numbered = !lists.empty() && lists.back() > 0;
        lines.line = numbered ? std::to_string(lists.back()++) + ". " : "• ";
      }
      continue;
    }
    if (hidden) {
      ++i;
      continue;
    }
    if (markup && c == '&') {
      const size_t next = decodeEntity(definition, i, lines.line);
      if (next != i) {
        i = next;
        continue;
      }
    }
    if (c == '\n' && !markup) {
      lines.breakLine();
    } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      lines.space();
    } else if (static_cast<unsigned char>(c) >= 0x20) {
      lines.line += c;
    }
    ++i;
  }
  lines.breakLine();
}
