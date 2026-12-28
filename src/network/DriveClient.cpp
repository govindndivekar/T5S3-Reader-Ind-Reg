#include "DriveClient.h"

#include <DriveFolder.h>
#include <HTTPClient.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFiClientSecure.h>

#include <algorithm>
#include <memory>

namespace {
constexpr char PART_FILE[] = "/.crosspoint/drive-download.part";
constexpr size_t BUFFER_SIZE = 8192;
constexpr int CONNECT_TIMEOUT_MS = 15000;
constexpr uint16_t RESPONSE_TIMEOUT_MS = 20000;
constexpr unsigned long STALL_TIMEOUT_MS = 20000;
constexpr unsigned long CANCEL_POLL_MS = 100;

// Receives the body in pieces. `total` is 0 when the server did not say how long it is.
using Sink = std::function<DriveClient::Result(const uint8_t* data, size_t len, size_t total)>;

// HttpDownloader waits for as long as the connection stays open, so a stalled download would freeze the reader.
// This gives up on a stall and can be cancelled.
DriveClient::Result get(const std::string& url, const followRedirects_t redirects, const Sink& sink,
                        const DriveClient::CancelCallback& cancel) {
  using Result = DriveClient::Result;

  std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[BUFFER_SIZE]);
  if (!buffer) {
    LOG_ERR("DRIVE", "Out of memory");
    return Result::NETWORK_ERROR;
  }

  WiFiClientSecure client;
  client.setInsecure();
  client.setHandshakeTimeout(CONNECT_TIMEOUT_MS / 1000);

  HTTPClient http;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(RESPONSE_TIMEOUT_MS);
  // HTTP/1.0 responses are never chunked, so the body can be read straight from the connection.
  http.useHTTP10(true);
  http.setFollowRedirects(redirects);
  if (!http.begin(client, url.c_str())) return Result::NETWORK_ERROR;

  const int status = http.GET();
  if (status <= 0) {
    LOG_ERR("DRIVE", "Request failed: %s", HTTPClient::errorToString(status).c_str());
    return Result::NETWORK_ERROR;
  }
  if (status != HTTP_CODE_OK) {
    LOG_ERR("DRIVE", "Unexpected status: %d", status);
    return status >= 500 || status == HTTP_CODE_TOO_MANY_REQUESTS ? Result::NETWORK_ERROR : Result::NOT_SHARED;
  }

  const size_t total = http.getSize() > 0 ? static_cast<size_t>(http.getSize()) : 0;
  size_t received = 0;
  size_t buffered = 0;
  unsigned long lastDataAt = millis();
  unsigned long lastPollAt = millis();

  while (total == 0 || received < total) {
    if (millis() - lastPollAt >= CANCEL_POLL_MS) {
      lastPollAt = millis();
      if (cancel && cancel()) return Result::CANCELLED;
    }

    const int available = client.available();
    if (available <= 0) {
      if (!client.connected()) break;
      if (millis() - lastDataAt > STALL_TIMEOUT_MS) {
        LOG_ERR("DRIVE", "Stalled after %zu bytes", received);
        return Result::NETWORK_ERROR;
      }
      delay(2);
      continue;
    }

    size_t wanted = std::min(static_cast<size_t>(available), BUFFER_SIZE - buffered);
    if (total > 0) wanted = std::min(wanted, total - received);
    const int count = client.read(buffer.get() + buffered, wanted);
    if (count <= 0) continue;
    lastDataAt = millis();
    received += count;
    buffered += count;

    if (buffered == BUFFER_SIZE) {
      const Result result = sink(buffer.get(), buffered, total);
      if (result != Result::OK) return result;
      buffered = 0;
      delay(1);
    }
  }

  if (total > 0 && received != total) {
    LOG_ERR("DRIVE", "Connection closed after %zu of %zu bytes", received, total);
    return Result::NETWORK_ERROR;
  }
  return buffered > 0 ? sink(buffer.get(), buffered, total) : Result::OK;
}
}  // namespace

DriveClient::Result DriveClient::listFolder(const std::string& folderId, std::vector<DriveFile>& files,
                                            const CancelCallback& cancel) {
  files.clear();
  DriveFolder::ListingParser parser(
      [&files](const std::string& id, const std::string& name) { files.push_back(DriveFile{id, name}); });

  // Google redirects to its sign-in page when a folder is private, so a redirect means the folder is not shared.
  const Result result = get(
      DriveFolder::listUrl(folderId), HTTPC_DISABLE_FOLLOW_REDIRECTS,
      [&parser](const uint8_t* data, const size_t len, size_t) {
        parser.feed(reinterpret_cast<const char*>(data), len);
        return Result::OK;
      },
      cancel);
  LOG_INF("DRIVE", "Folder listing: result %d, %zu files", static_cast<int>(result), files.size());
  return result;
}

DriveClient::Result DriveClient::downloadBook(const DriveFile& file, const std::string& destPath,
                                              const ProgressCallback& progress, const CancelCallback& cancel) {
  Storage.mkdir("/.crosspoint");
  FsFile part;
  if (!Storage.openFileForWrite("DRIVE", PART_FILE, part)) return Result::FILE_ERROR;

  size_t written = 0;
  Result result = get(
      DriveFolder::downloadUrl(file.id), HTTPC_STRICT_FOLLOW_REDIRECTS,
      [&](const uint8_t* data, const size_t len, const size_t total) {
        // Google reports some failures as a web page with a success status.
        if (written == 0 &&
            !DriveFolder::matchesBookType(file.name, std::string_view(reinterpret_cast<const char*>(data), len))) {
          LOG_ERR("DRIVE", "The download is not a book");
          return Result::UNAVAILABLE;
        }
        if (part.write(data, len) != len) return Result::FILE_ERROR;
        written += len;
        if (progress) progress(written, total);
        return Result::OK;
      },
      cancel);

  if (!part.close() && result == Result::OK) result = Result::FILE_ERROR;
  if (result == Result::NOT_SHARED || (result == Result::OK && written == 0)) result = Result::UNAVAILABLE;
  if (result == Result::OK && !Storage.rename(PART_FILE, destPath.c_str())) result = Result::FILE_ERROR;
  if (result != Result::OK) Storage.remove(PART_FILE);

  LOG_INF("DRIVE", "Download: result %d, %zu bytes", static_cast<int>(result), written);
  return result;
}
