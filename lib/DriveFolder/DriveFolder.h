#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

/**
 * Helpers for reading a Google Drive folder that is shared as "Anyone with the link".
 * Plain C++ with no Arduino dependencies, so it can be tested on a computer.
 */
namespace DriveFolder {

/** Returns the folder id in a pasted folder link (or a bare id), or "" if there is none. */
std::string extractFolderId(std::string_view link);

/** The page that lists a shared folder without a sign-in. */
std::string listUrl(const std::string& folderId);

/** The address that serves a shared file's bytes. */
std::string downloadUrl(const std::string& fileId);

/** Whether the reader can open a file with this name. */
bool isSupportedBook(std::string_view fileName);

/** Whether the first bytes of a download are a web page, such as a Google error page, and not a book. */
bool looksLikeWebPage(std::string_view firstBytes);

/** Whether the first bytes of a download fit the kind of book its file name says it is. */
bool matchesBookType(std::string_view fileName, std::string_view firstBytes);

/**
 * Finds the files in a folder listing page. The page is fed in pieces as it arrives, so its size does not matter.
 * Files kept in Drive are links to drive.google.com/file/d/<id>/..., with the file name as the link's text.
 */
class ListingParser {
 public:
  using FileCallback = std::function<void(const std::string& id, const std::string& name)>;

  explicit ListingParser(FileCallback onFile) : onFile(std::move(onFile)) {}

  void feed(const char* data, size_t len);

  /** Whether the page's closing tag has arrived. */
  bool reachedEnd() const { return ended; }

 private:
  enum class State { TEXT, TAG, SKIP_ELEMENT };

  void feedChar(char c);
  void handleTag();

  FileCallback onFile;
  State state = State::TEXT;
  std::string tag;
  char quote = 0;
  bool ended = false;
  std::string skipUntil;
  std::string linkId;
  std::string linkText;
};

}  // namespace DriveFolder
