#include "DriveClient.h"

#include <DriveFolder.h>
#include <HTTPClient.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <lwip/sockets.h>

#include <algorithm>
#include <functional>
#include <memory>

namespace {
constexpr char PART_FILE[] = "/.crosspoint/drive-download.part";
constexpr size_t BUFFER_SIZE = 8192;
constexpr int CONNECT_TIMEOUT_MS = 15000;
constexpr uint16_t RESPONSE_TIMEOUT_MS = 20000;
constexpr unsigned long STALL_TIMEOUT_MS = 20000;

struct Response {
  // Receives the body in pieces. `total` is 0 when the server did not say how long it is.
  std::function<DriveClient::Result(const uint8_t* data, size_t len, size_t total)> onData;
  // Whether everything needed has arrived. Only asked when the server did not say how long the body is.
  std::function<bool()> isComplete;
};

std::string hostOf(const std::string& url) {
  const size_t start = url.find("://") + 3;
  return url.substr(start, url.find('/', start) - start);
}

// Whether the server has closed the connection and everything it sent has been read. WiFiClientSecure only notices
// a close that comes with a TLS goodbye message, and otherwise reports the connection as open for good.
bool closedByServer(const WiFiClientSecure& client) {
  char byte;
  return recv(client.fd(), &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0;
}

// HttpDownloader waits for as long as the connection stays open, so a stalled download would never end.
// This gives up on a stall and can be cancelled.
DriveClient::Result get(const std::string& url, const followRedirects_t redirects, const Response& response,
                        DriveClient::Transfer& transfer) {
  using Result = DriveClient::Result;
  using Step = DriveClient::Step;

  std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[BUFFER_SIZE]);
  if (!buffer) {
    LOG_ERR("DRIVE", "Out of memory");
    return Result::NETWORK_ERROR;
  }

  const std::string host = hostOf(url);
  transfer.code = 0;
  transfer.step = Step::LOOKUP;
  IPAddress address;
  if (!WiFi.hostByName(host.c_str(), address)) {
    LOG_ERR("DRIVE", "Could not look up %s", host.c_str());
    return Result::NETWORK_ERROR;
  }
  if (transfer.cancel) return Result::CANCELLED;

  WiFiClientSecure client;
  client.setInsecure();
  client.setHandshakeTimeout(CONNECT_TIMEOUT_MS / 1000);

  // begin() drops a connection that is already open, so connect after it. GET() then uses this connection.
  HTTPClient http;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(RESPONSE_TIMEOUT_MS);
  // HTTP/1.0 responses are never chunked, so the body can be read straight from the connection.
  http.useHTTP10(true);
  http.setFollowRedirects(redirects);
  if (!http.begin(client, url.c_str())) return Result::NETWORK_ERROR;

  transfer.step = Step::CONNECT;
  if (!client.connect(host.c_str(), 443, CONNECT_TIMEOUT_MS)) {
    char reason[80] = "";
    transfer.code = client.lastError(reason, sizeof(reason));
    LOG_ERR("DRIVE", "Could not connect to %s: %d %s", host.c_str(), transfer.code.load(), reason);
    return Result::NETWORK_ERROR;
  }
  if (transfer.cancel) return Result::CANCELLED;

  transfer.step = Step::REQUEST;
  const int status = http.GET();
  transfer.code = status;
  if (status <= 0) {
    LOG_ERR("DRIVE", "Request failed: %s", HTTPClient::errorToString(status).c_str());
    return Result::NETWORK_ERROR;
  }
  if (status != HTTP_CODE_OK) {
    LOG_ERR("DRIVE", "Unexpected status: %d", status);
    return status >= 500 || status == HTTP_CODE_TOO_MANY_REQUESTS ? Result::NETWORK_ERROR : Result::NOT_SHARED;
  }

  transfer.step = Step::RECEIVE;
  const size_t total = http.getSize() > 0 ? static_cast<size_t>(http.getSize()) : 0;
  size_t received = 0;
  size_t buffered = 0;
  unsigned long lastDataAt = millis();

  const auto flush = [&] {
    const Result result = buffered > 0 ? response.onData(buffer.get(), buffered, total) : Result::OK;
    buffered = 0;
    return result;
  };

  while (total == 0 || received < total) {
    if (transfer.cancel) return Result::CANCELLED;

    const int available = client.available();
    if (available <= 0) {
      if (total == 0) {
        const Result result = flush();
        if (result != Result::OK) return result;
        if (response.isComplete && response.isComplete()) return Result::OK;
      }
      if (!client.connected() || closedByServer(client)) break;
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
    if (count <= 0) {
      delay(2);
      continue;
    }
    lastDataAt = millis();
    received += count;
    buffered += count;

    if (buffered == BUFFER_SIZE) {
      const Result result = flush();
      if (result != Result::OK) return result;
      delay(1);
    }
  }

  if (total > 0 && received != total) {
    LOG_ERR("DRIVE", "Connection closed after %zu of %zu bytes", received, total);
    return Result::NETWORK_ERROR;
  }
  return flush();
}
}  // namespace

const char* DriveClient::stepName(const Step step) {
  switch (step) {
    case Step::LOOKUP:
      return "lookup";
    case Step::CONNECT:
      return "connect";
    case Step::REQUEST:
      return "request";
    case Step::RECEIVE:
    default:
      return "receive";
  }
}

DriveClient::Result DriveClient::listFolder(const std::string& folderId, std::vector<DriveFile>& files,
                                            Transfer& transfer) {
  files.clear();
  DriveFolder::ListingParser parser(
      [&files](const std::string& id, const std::string& name) { files.push_back(DriveFile{id, name}); });

  Response response;
  response.onData = [&parser](const uint8_t* data, const size_t len, size_t) {
    parser.feed(reinterpret_cast<const char*>(data), len);
    return Result::OK;
  };
  response.isComplete = [&parser] { return parser.reachedEnd(); };

  // Google redirects to its sign-in page when a folder is private, so a redirect means the folder is not shared.
  Result result = get(DriveFolder::listUrl(folderId), HTTPC_DISABLE_FOLLOW_REDIRECTS, response, transfer);
  if (result == Result::OK && files.empty() && !parser.reachedEnd()) result = Result::NETWORK_ERROR;
  LOG_INF("DRIVE", "Folder listing: result %d, %zu files", static_cast<int>(result), files.size());
  return result;
}

DriveClient::Result DriveClient::downloadBook(const DriveFile& file, const std::string& destPath, Transfer& transfer) {
  Storage.mkdir("/.crosspoint");
  FsFile part;
  if (!Storage.openFileForWrite("DRIVE", PART_FILE, part)) return Result::FILE_ERROR;

  size_t written = 0;
  Response response;
  response.onData = [&](const uint8_t* data, const size_t len, const size_t total) {
    // Google reports some failures as a web page with a success status.
    if (written == 0 &&
        !DriveFolder::matchesBookType(file.name, std::string_view(reinterpret_cast<const char*>(data), len))) {
      LOG_ERR("DRIVE", "The download is not a book");
      return Result::UNAVAILABLE;
    }
    if (part.write(data, len) != len) return Result::FILE_ERROR;
    written += len;
    transfer.total = total;
    transfer.downloaded = written;
    return Result::OK;
  };
  Result result = get(DriveFolder::downloadUrl(file.id), HTTPC_STRICT_FOLLOW_REDIRECTS, response, transfer);

  if (!part.close() && result == Result::OK) result = Result::FILE_ERROR;
  if (result == Result::NOT_SHARED || (result == Result::OK && written == 0)) result = Result::UNAVAILABLE;
  if (result == Result::OK && !Storage.rename(PART_FILE, destPath.c_str())) result = Result::FILE_ERROR;
  if (result != Result::OK) Storage.remove(PART_FILE);

  LOG_INF("DRIVE", "Download: result %d, %zu bytes", static_cast<int>(result), written);
  return result;
}
