#include "DriveBooksActivity.h"

#include <DriveFolder.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/StringUtils.h"

namespace {
constexpr char BOOKS_FOLDER[] = "/Books";
// One Drive file id per line. Keeps books that were deleted or moved on the reader from coming back.
constexpr char DOWNLOADED_IDS_FILE[] = "/.crosspoint/drive_downloaded.txt";
constexpr size_t MAX_FILE_NAME_BYTES = 180;
constexpr int PROGRESS_STEP_PERCENT = 10;

std::set<std::string> loadDownloadedIds() {
  std::set<std::string> ids;
  FsFile file;
  if (!Storage.exists(DOWNLOADED_IDS_FILE) || !Storage.openFileForRead("DRIVE", DOWNLOADED_IDS_FILE, file)) return ids;

  std::string line;
  char chunk[256];
  int count;
  while ((count = file.read(chunk, sizeof(chunk))) > 0) {
    for (int i = 0; i < count; i++) {
      if (chunk[i] != '\n') {
        line += chunk[i];
      } else if (!line.empty()) {
        ids.insert(std::move(line));
        line.clear();
      }
    }
  }
  file.close();
  return ids;
}

void rememberDownloadedId(const std::string& id) {
  FsFile file = Storage.open(DOWNLOADED_IDS_FILE, O_WRONLY | O_CREAT | O_APPEND);
  const std::string line = id + "\n";
  if (!file || file.write(line.data(), line.size()) != line.size()) {
    LOG_ERR("DRIVE", "Could not record a downloaded book");
  }
  if (file) file.close();
}

std::string destinationFor(const std::string& name) {
  const size_t dot = name.rfind('.');
  return std::string(BOOKS_FOLDER) + "/" + StringUtils::sanitizeFilename(name.substr(0, dot), MAX_FILE_NAME_BYTES) +
         name.substr(dot);
}
}  // namespace

void DriveBooksActivity::onEnter() {
  Activity::onEnter();

  folderId = DriveFolder::extractFolderId(SETTINGS.driveFolderLink);
  if (folderId.empty()) {
    setState(State::NO_LINK);
    return;
  }
  connect();
}

void DriveBooksActivity::onExit() {
  Activity::onExit();

  WiFi.disconnect(false);
  delay(30);
  WiFi.mode(WIFI_OFF);
  delay(30);
}

// A download can outlast the sleep timeout, and the main loop only counts idle time between calls to loop().
// Staying awake briefly after a change restarts that timer, so the result is not replaced by the sleep screen.
bool DriveBooksActivity::preventAutoSleep() {
  constexpr unsigned long GRACE_MS = 2000;
  return state == State::LISTING || state == State::DOWNLOADING || millis() - stateChangedAt < GRACE_MS;
}

void DriveBooksActivity::connect() {
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
    startListing();
    return;
  }

  state = State::WIFI_SELECTION;
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             finish();
                           } else {
                             startListing();
                           }
                         });
}

void DriveBooksActivity::startListing() {
  {
    RenderLock lock(*this);
    queue.clear();
    queueIndex = 0;
    addedNames.clear();
    failedCount = 0;
    unsupportedCount = 0;
    stopped = false;
  }
  setState(State::LISTING);
}

void DriveBooksActivity::setState(const State newState) {
  {
    RenderLock lock(*this);
    state = newState;
  }
  stateChangedAt = millis();
  requestUpdate(true);
}

void DriveBooksActivity::fail(const char* message) {
  {
    RenderLock lock(*this);
    errorMessage = message;
    state = State::ERROR;
  }
  stateChangedAt = millis();
  requestUpdate(true);
}

// The main loop does not run during a transfer, so read the input here.
bool DriveBooksActivity::cancelRequested() {
  mappedInput.update();
  MappedInputManager::TouchPoint point{};
  MappedInputManager::Button button;
  const bool backTapped = mappedInput.wasTouchTapped(point, renderer) &&
                          resolveTouchButtonHint(point.x, point.y, button) &&
                          button == MappedInputManager::Button::Back;
  // The EPD47 board has one button, which the main loop treats as Back when it is pressed briefly.
  return backTapped || mappedInput.wasTouchHomeButtonPressed() ||
         mappedInput.wasReleased(MappedInputManager::Button::Back) ||
         mappedInput.wasReleased(MappedInputManager::Button::Power);
}

void DriveBooksActivity::listFolder() {
  std::vector<DriveFile> files;
  const auto result = DriveClient::listFolder(folderId, files, [this] { return cancelRequested(); });
  switch (result) {
    case DriveClient::Result::OK:
      break;
    case DriveClient::Result::CANCELLED:
      finish();
      return;
    case DriveClient::Result::NOT_SHARED:
      fail(tr(STR_DRIVE_NOT_SHARED));
      return;
    default:
      fail(tr(STR_DRIVE_CONNECTION_FAILED));
      return;
  }

  downloadedIds = loadDownloadedIds();
  std::vector<DriveFile> newBooks;
  int unsupported = 0;
  for (auto& file : files) {
    if (!DriveFolder::isSupportedBook(file.name)) {
      unsupported++;
    } else if (downloadedIds.count(file.id) == 0 && !Storage.exists(destinationFor(file.name).c_str())) {
      newBooks.push_back(std::move(file));
    }
  }

  if (!newBooks.empty()) Storage.mkdir(BOOKS_FOLDER);

  const bool nothingNew = newBooks.empty();
  {
    RenderLock lock(*this);
    queue = std::move(newBooks);
    unsupportedCount = unsupported;
    progressPercent = -1;
  }
  setState(nothingNew ? State::DONE : State::DOWNLOADING);
}

void DriveBooksActivity::downloadNext() {
  const DriveFile& book = queue[queueIndex];
  const std::string destPath = destinationFor(book.name);

  // Two files in the folder can have the same name. Keep the first.
  auto result = DriveClient::Result::OK;
  const bool alreadyThere = Storage.exists(destPath.c_str());
  if (!alreadyThere) {
    result = DriveClient::downloadBook(
        book, destPath,
        [this](const size_t downloaded, const size_t total) {
          if (total == 0) return;
          // Each update redraws the e-paper screen, so only show whole steps.
          const int percent = static_cast<int>(static_cast<uint64_t>(downloaded) * 100 / total);
          const int step = percent / PROGRESS_STEP_PERCENT * PROGRESS_STEP_PERCENT;
          if (step != progressPercent) {
            progressPercent = step;
            requestUpdate(true);
          }
        },
        [this] { return cancelRequested(); });
  }

  if (result == DriveClient::Result::FILE_ERROR) {
    fail(tr(STR_DRIVE_SD_ERROR));
    return;
  }
  if (result == DriveClient::Result::OK && !alreadyThere) {
    rememberDownloadedId(book.id);
    // An older book with the same path may have left its cache behind.
    if (FsHelpers::hasEpubExtension(destPath)) Epub(destPath, "/.crosspoint").clearCache();
  }

  bool finished = false;
  {
    RenderLock lock(*this);
    if (result == DriveClient::Result::CANCELLED) {
      stopped = true;
    } else if (result != DriveClient::Result::OK) {
      failedCount++;
      // Without Wi-Fi the rest would fail too, each after a long wait.
      if (WiFi.status() != WL_CONNECTED) {
        failedCount += static_cast<int>(queue.size() - queueIndex - 1);
        stopped = true;
      }
    } else if (!alreadyThere) {
      addedNames.push_back(book.name.substr(0, book.name.rfind('.')));
    }
    queueIndex++;
    progressPercent = -1;
    finished = stopped || queueIndex >= queue.size();
  }
  if (finished) {
    setState(State::DONE);
  } else {
    requestUpdate(true);
  }
}

void DriveBooksActivity::loop() {
  if (state == State::WIFI_SELECTION) return;

  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  if (state == State::LISTING) {
    listFolder();
  } else if (state == State::DOWNLOADING) {
    downloadNext();
  } else if ((state == State::ERROR || (state == State::DONE && failedCount > 0)) &&
             mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
    connect();
  }
}

void DriveBooksActivity::drawLines(int& y, const int fontId, const char* text, const bool bold) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth() - metrics.contentSidePadding * 2;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  for (const auto& line : renderer.wrappedText(fontId, text, width, 6, style)) {
    renderer.drawText(fontId, metrics.contentSidePadding, y, line.c_str(), true, style);
    y += renderer.getLineHeight(fontId);
  }
  y += metrics.verticalSpacing;
}

void DriveBooksActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int contentWidth = pageWidth - metrics.contentSidePadding * 2;

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_GET_NEW_BOOKS));

  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  const char* confirmLabel = "";
  const char* backLabel = tr(STR_BACK);

  switch (state) {
    case State::WIFI_SELECTION:
      break;

    case State::NO_LINK:
      drawLines(y, UI_12_FONT_ID, tr(STR_DRIVE_SETUP_TITLE), true);
      drawLines(y, UI_10_FONT_ID, tr(STR_DRIVE_SETUP_1));
      drawLines(y, UI_10_FONT_ID, tr(STR_DRIVE_SETUP_2));
      drawLines(y, UI_10_FONT_ID, tr(STR_DRIVE_SETUP_3));
      break;

    case State::LISTING:
      drawLines(y, UI_12_FONT_ID, tr(STR_DRIVE_CHECKING));
      backLabel = tr(STR_CANCEL);
      break;

    case State::DOWNLOADING: {
      if (queueIndex >= queue.size()) break;
      char counter[48];
      snprintf(counter, sizeof(counter), tr(STR_DRIVE_PROGRESS), static_cast<int>(queueIndex + 1),
               static_cast<int>(queue.size()));
      drawLines(y, UI_12_FONT_ID, counter, true);
      const auto name = BaseTheme::truncatedTextForRole(renderer, UI_10_FONT_ID, TextRole::UserContent,
                                                        queue[queueIndex].name.c_str(), contentWidth);
      BaseTheme::drawTextForRole(renderer, UI_10_FONT_ID, TextRole::UserContent, metrics.contentSidePadding, y,
                                 name.c_str());
      y += BaseTheme::getLineHeightForRole(renderer, UI_10_FONT_ID, TextRole::UserContent) + metrics.verticalSpacing;
      if (progressPercent >= 0) {
        GUI.drawProgressBar(renderer, Rect{metrics.contentSidePadding, y, contentWidth, metrics.progressBarHeight},
                            progressPercent, 100);
      }
      backLabel = tr(STR_CANCEL);
      break;
    }

    case State::DONE: {
      char line[96];
      if (addedNames.empty()) {
        const bool incomplete = failedCount > 0 || stopped;
        drawLines(y, UI_12_FONT_ID, incomplete ? tr(STR_DRIVE_NONE_ADDED) : tr(STR_DRIVE_NOTHING_NEW), true);
      } else {
        snprintf(line, sizeof(line), tr(STR_DRIVE_ADDED), static_cast<int>(addedNames.size()));
        drawLines(y, UI_12_FONT_ID, line, true);
      }
      if (failedCount > 0) {
        snprintf(line, sizeof(line), tr(STR_DRIVE_FAILED_COUNT), failedCount);
        drawLines(y, UI_10_FONT_ID, line);
        confirmLabel = tr(STR_RETRY);
      }
      if (unsupportedCount > 0) {
        snprintf(line, sizeof(line), tr(STR_DRIVE_UNSUPPORTED_COUNT), unsupportedCount);
        drawLines(y, UI_10_FONT_ID, line);
      }
      const int listHeight = pageHeight - y - metrics.buttonHintsHeight - metrics.verticalSpacing * 2;
      if (!addedNames.empty()) {
        GUI.drawList(
            renderer, Rect{0, y, pageWidth, listHeight}, static_cast<int>(addedNames.size()), -1,
            [this](const int index) { return addedNames[index]; }, nullptr, [](int) { return UIIcon::Book; }, nullptr,
            false, TextRole::UserContent);
      }
      break;
    }

    case State::ERROR:
      drawLines(y, UI_12_FONT_ID, tr(STR_DRIVE_ERROR_TITLE), true);
      drawLines(y, UI_10_FONT_ID, errorMessage.c_str());
      confirmLabel = tr(STR_RETRY);
      break;
  }

  const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
