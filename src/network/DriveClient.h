#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

struct DriveFile {
  std::string id;
  std::string name;
};

/**
 * Reads a Google Drive folder that is shared as "Anyone with the link", without a Google sign-in.
 * Needs a Wi-Fi connection. The calls block until they finish, fail, or are cancelled.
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

  using ProgressCallback = std::function<void(size_t downloaded, size_t total)>;
  // Polled during a transfer. Return true to stop it.
  using CancelCallback = std::function<bool()>;

  static Result listFolder(const std::string& folderId, std::vector<DriveFile>& files, const CancelCallback& cancel);

  /** Downloads to a temporary file first, so destPath only ever holds a complete book. */
  static Result downloadBook(const DriveFile& file, const std::string& destPath, const ProgressCallback& progress,
                             const CancelCallback& cancel);
};
