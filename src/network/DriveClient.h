#pragma once

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

struct DriveFile {
  std::string id;
  std::string name;
};

/**
 * Reads a Google Drive folder that is shared as "Anyone with the link", without a Google sign-in.
 * Needs a Wi-Fi connection. The calls block until they finish, fail, or are cancelled, so run them on their own task.
 */
class DriveClient {
 public:
  enum class Result {
    OK,
    CANCELLED,
    NETWORK_ERROR,
    NOT_SHARED,   // the folder is private or does not exist
    UNAVAILABLE,  // Google did not send the book, for example because its download limit was reached
    FILE_ERROR,   // the SD card could not be written
  };

  enum class Step { LOOKUP, CONNECT, REQUEST, RECEIVE };

  /** Shared between the task that runs a call and the task that shows it. */
  struct Transfer {
    std::atomic<bool> cancel{false};
    std::atomic<Step> step{Step::LOOKUP};
    std::atomic<int> code{0};  // HTTP status or library error of the last step
    std::atomic<size_t> downloaded{0};
    std::atomic<size_t> total{0};  // 0 while the size is unknown
  };

  static Result listFolder(const std::string& folderId, std::vector<DriveFile>& files, Transfer& transfer);

  /** Downloads to a temporary file first, so destPath only ever holds a complete book. */
  static Result downloadBook(const DriveFile& file, const std::string& destPath, Transfer& transfer);

  static const char* stepName(Step step);
};
