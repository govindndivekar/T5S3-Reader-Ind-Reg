#include "DriveFolder.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace DriveFolder {

namespace {
constexpr size_t MIN_ID_LENGTH = 25;
constexpr size_t MAX_ID_LENGTH = 128;
constexpr size_t MAX_TAG_LENGTH = 2048;
constexpr size_t MAX_NAME_LENGTH = 1024;

bool isIdChar(const char c) { return isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; }

bool isSpace(const char c) { return isspace(static_cast<unsigned char>(c)); }

// The id at the start of `text`, or "" if the text there is too short or too long to be one.
std::string leadingId(const std::string_view text) {
  size_t len = 0;
  while (len < text.size() && isIdChar(text[len])) len++;
  if (len < MIN_ID_LENGTH || len > MAX_ID_LENGTH) return "";
  return std::string(text.substr(0, len));
}

std::string idAfter(const std::string_view text, const std::string_view marker) {
  const size_t pos = text.find(marker);
  return pos == std::string_view::npos ? "" : leadingId(text.substr(pos + marker.size()));
}

std::string toLower(const std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](const unsigned char c) { return tolower(c); });
  return out;
}

bool endsWithIgnoreCase(const std::string_view text, const std::string_view suffix) {
  return text.size() > suffix.size() && toLower(text.substr(text.size() - suffix.size())) == suffix;
}

void appendUtf8(std::string& out, const uint32_t cp) {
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

// Decodes one entity body such as "amp" or "#39". Returns false if it is not one we know.
bool decodeEntity(const std::string& body, std::string& out) {
  if (body.size() > 1 && body[0] == '#') {
    const bool hex = body[1] == 'x' || body[1] == 'X';
    const char* digits = body.c_str() + (hex ? 2 : 1);
    char* end = nullptr;
    const unsigned long cp = strtoul(digits, &end, hex ? 16 : 10);
    if (end == digits || *end != '\0' || cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    appendUtf8(out, static_cast<uint32_t>(cp));
    return true;
  }
  if (body == "amp") {
    out += '&';
  } else if (body == "lt") {
    out += '<';
  } else if (body == "gt") {
    out += '>';
  } else if (body == "quot") {
    out += '"';
  } else if (body == "apos") {
    out += '\'';
  } else if (body == "nbsp") {
    out += ' ';
  } else {
    return false;
  }
  return true;
}

std::string decodeEntities(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '&') {
      const size_t semicolon = text.find(';', i);
      if (semicolon != std::string::npos && semicolon - i <= 10 &&
          decodeEntity(text.substr(i + 1, semicolon - i - 1), out)) {
        i = semicolon;
        continue;
      }
    }
    out += text[i];
  }
  return out;
}

std::string collapseSpaces(const std::string& text) {
  std::string out;
  bool pendingSpace = false;
  for (const char c : text) {
    if (isSpace(c)) {
      pendingSpace = !out.empty();
      continue;
    }
    if (pendingSpace) out += ' ';
    pendingSpace = false;
    out += c;
  }
  return out;
}

std::string tagName(const std::string& tag) {
  size_t len = 0;
  while (len < tag.size() && !isSpace(tag[len]) && (tag[len] != '/' || len == 0)) len++;
  return toLower(std::string_view(tag).substr(0, len));
}
}  // namespace

std::string extractFolderId(std::string_view link) {
  while (!link.empty() && isSpace(link.front())) link.remove_prefix(1);
  while (!link.empty() && isSpace(link.back())) link.remove_suffix(1);

  for (const std::string_view marker : {"/folders/", "?id=", "&id="}) {
    std::string id = idAfter(link, marker);
    if (!id.empty()) return id;
  }

  std::string id = leadingId(link);
  return id.size() == link.size() ? id : "";
}

std::string listUrl(const std::string& folderId) {
  return "https://drive.google.com/embeddedfolderview?id=" + folderId;
}

std::string downloadUrl(const std::string& fileId) {
  // confirm=t skips the "can't scan this file for viruses" page that Google shows for large files.
  return "https://drive.usercontent.google.com/download?id=" + fileId + "&export=download&confirm=t";
}

bool isSupportedBook(const std::string_view fileName) {
  for (const std::string_view extension : {".epub", ".xtc", ".xtch", ".txt", ".md"}) {
    if (endsWithIgnoreCase(fileName, extension)) return true;
  }
  return false;
}

bool looksLikeWebPage(std::string_view firstBytes) {
  if (firstBytes.substr(0, 3) == "\xEF\xBB\xBF") firstBytes.remove_prefix(3);
  while (!firstBytes.empty() && isSpace(firstBytes.front())) firstBytes.remove_prefix(1);
  const std::string start = toLower(firstBytes.substr(0, 14));
  return start == "<!doctype html" || start.compare(0, 5, "<html") == 0;
}

bool matchesBookType(const std::string_view fileName, const std::string_view firstBytes) {
  if (firstBytes.empty() || looksLikeWebPage(firstBytes)) return false;
  return !endsWithIgnoreCase(fileName, ".epub") || firstBytes.substr(0, 4) == "PK\x03\x04";
}

void ListingParser::feed(const char* data, const size_t len) {
  for (size_t i = 0; i < len; i++) feedChar(data[i]);
}

void ListingParser::feedChar(const char c) {
  switch (state) {
    case State::TEXT:
      if (c == '<') {
        state = State::TAG;
        tag.clear();
        quote = 0;
      } else if (!linkId.empty() && linkText.size() < MAX_NAME_LENGTH) {
        linkText += c;
      }
      break;

    case State::TAG:
      if (quote == 0 && c == '>') {
        state = State::TEXT;
        handleTag();
        break;
      }
      // A '>' inside a quoted attribute value does not end the tag.
      if (quote != 0) {
        if (c == quote) quote = 0;
      } else if ((c == '"' || c == '\'') && !tag.empty() && tag.back() == '=') {
        quote = c;
      }
      if (tag.size() < MAX_TAG_LENGTH) tag += c;
      break;

    case State::SKIP_ELEMENT:
      // `tag` holds the last few characters, to spot the closing tag.
      tag += static_cast<char>(tolower(static_cast<unsigned char>(c)));
      if (tag.size() > skipUntil.size()) tag.erase(0, 1);
      if (tag == skipUntil) {
        state = State::TAG;
        quote = 0;
      }
      break;
  }
}

void ListingParser::handleTag() {
  const std::string name = tagName(tag);

  if (name == "script" || name == "style") {
    skipUntil = "</" + name;
    tag.clear();
    state = State::SKIP_ELEMENT;
    return;
  }

  if (name == "/html") {
    ended = true;
    return;
  }

  if (name == "a") {
    linkId = idAfter(tag, "://drive.google.com/file/d/");
    linkText.clear();
    return;
  }

  if (name == "/a" && !linkId.empty()) {
    const std::string fileName = collapseSpaces(decodeEntities(linkText));
    if (!fileName.empty()) onFile(linkId, fileName);
    linkId.clear();
    linkText.clear();
  }
}

}  // namespace DriveFolder
