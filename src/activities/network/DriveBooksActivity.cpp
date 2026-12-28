#include "DriveBooksActivity.h"

#include <DriveFolder.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <utility>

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
// What happened during the last run, for finding faults. Holds no links or book names.
constexpr char LOG_FILE[] = "/drive_log.txt";
constexpr size_t MAX_FILE_NAME_BYTES = 180;
constexpr int PROGRESS_STEP_PERCENT = 10;
constexpr uint32_t JOB_STACK_BYTES = 12288;
// DriveClient gives up by itself sooner than this. It only matters when a call inside the network library hangs.
constexpr unsigned long STUCK_TIMEOUT_MS = 75000;
constexpr unsigned long EXIT_WAIT_MS = 1500;

// Set while a network task runs. A cancelled task can take a while to notice, and two at once would share a file.
std::atomic<bool> jobRunning{false};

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

// One network call. The task only touches this, never the activity.
struct DriveBooksActivity::Job {
  DriveClient::Transfer transfer;
  std::string folderId;  // set to list a folder
  DriveFile book;        // otherwise, the book to download
  std::string destPath;

  std::vector<DriveFile> files;
  DriveClient::Result result = DriveClient::Result::NETWORK_ERROR;
  bool started = false;  // used by the activity only
  std::atomic<size_t> largestFreeBlock{0};
  std::atomic<bool> done{false};

  static bool start(const std::shared_ptr<Job>& job) {
    jobRunning = true;
    auto* taskJob = new std::shared_ptr<Job>(job);
    if (xTaskCreatePinnedToCore(&Job::taskMain, "DriveJob", JOB_STACK_BYTES, taskJob, 1, nullptr,
                                ARDUINO_RUNNING_CORE) == pdPASS) {
      return true;
    }
    delete taskJob;
    jobRunning = false;
    return false;
  }

 private:
  static void taskMain(void* param) {
    {
      // vTaskDelete() does not return, so everything the task owns must be released before it.
      const std::unique_ptr<std::shared_ptr<Job>> owner(static_cast<std::shared_ptr<Job>*>(param));
      (*owner)->run();
    }
    jobRunning = false;
    vTaskDelete(nullptr);
  }

  void run() {
    largestFreeBlock = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    result = folderId.empty() ? DriveClient::downloadBook(book, destPath, transfer)
                              : DriveClient::listFolder(folderId, files, transfer);
    done = true;
  }
};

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

  cancelJob();
  // Let the task close its connection and file before Wi-Fi goes off.
  const unsigned long waitStart = millis();
  while (jobRunning && millis() - waitStart < EXIT_WAIT_MS) delay(10);

  WiFi.disconnect(false);
  delay(30);
  WiFi.mode(WIFI_OFF);
  delay(30);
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
    failureDetails.clear();
  }
  prepareJob();
  job->folderId = folderId;
  setState(State::LISTING);
  Storage.remove(LOG_FILE);
  logLine("list folder");
}

void DriveBooksActivity::setState(const State newState) {
  {
    RenderLock lock(*this);
    state = newState;
  }
  requestUpdate(true);
}

void DriveBooksActivity::fail(const char* message) {
  {
    RenderLock lock(*this);
    errorMessage = message;
    state = State::ERROR;
  }
  requestUpdate(true);
}

void DriveBooksActivity::prepareJob() {
  job = std::make_shared<Job>();
  lastProgressAt = millis();
  lastStep = DriveClient::Step::LOOKUP;
  lastDownloaded = 0;
}

void DriveBooksActivity::cancelJob() {
  if (job) job->transfer.cancel = true;
  job.reset();
}

// Opens and closes the file each time, so the last line survives a restart.
void DriveBooksActivity::logLine(const char* what, const Job* loggedJob) const {
  char line[160];
  int length =
      snprintf(line, sizeof(line), "%lu ms: %s, %u KB free, largest %u KB, lowest %u KB", millis(), what,
               static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
               static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
               static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024));
  if (loggedJob) {
    length += snprintf(line + length, sizeof(line) - length, ", code %d, %u of %u bytes",
                       loggedJob->transfer.code.load(), static_cast<unsigned>(loggedJob->transfer.downloaded),
                       static_cast<unsigned>(loggedJob->transfer.total));
  }
  LOG_INF("DRIVE", "%s", line);
  FsFile file = Storage.open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return;
  line[length++] = '\n';
  file.write(line, length);
  file.close();
}

void DriveBooksActivity::recordFailure(const Job& failedJob) {
  char details[96];
  snprintf(details, sizeof(details), tr(STR_DRIVE_DETAILS),
           failedJob.started ? DriveClient::stepName(failedJob.transfer.step) : "start", failedJob.transfer.code.load(),
           static_cast<int>(failedJob.largestFreeBlock / 1024));
  LOG_ERR("DRIVE", "%s", details);
  RenderLock lock(*this);
  failureDetails = details;
}

void DriveBooksActivity::pollJob() {
  if (!job->started && !jobRunning) {
    if (!Job::start(job)) {
      recordFailure(*job);
      cancelJob();
      fail(tr(STR_DRIVE_CONNECTION_FAILED));
      return;
    }
    job->started = true;
  }

  if (job->done) {
    const auto finishedJob = std::move(job);
    job.reset();
    logLine(finishedJob->result == DriveClient::Result::OK ? "finished" : "failed", finishedJob.get());
    if (state == State::LISTING) {
      onListed(*finishedJob);
    } else {
      onDownloaded(*finishedJob);
    }
    return;
  }

  const auto step = job->transfer.step.load();
  const size_t downloaded = job->transfer.downloaded;
  if (step != lastStep || downloaded != lastDownloaded) {
    if (step != lastStep) logLine(DriveClient::stepName(step), job.get());
    lastStep = step;
    lastDownloaded = downloaded;
    lastProgressAt = millis();
  } else if (millis() - lastProgressAt > STUCK_TIMEOUT_MS) {
    recordFailure(*job);
    cancelJob();
    fail(tr(STR_DRIVE_STUCK));
    logLine("stuck");
    return;
  }

  const size_t total = job->transfer.total;
  if (total == 0) return;
  // Each update redraws the e-paper screen, so only show whole steps.
  const int percent = static_cast<int>(static_cast<uint64_t>(downloaded) * 100 / total);
  const int shown = percent / PROGRESS_STEP_PERCENT * PROGRESS_STEP_PERCENT;
  if (shown != progressPercent) {
    progressPercent = shown;
    requestUpdate(true);
  }
}

void DriveBooksActivity::onListed(const Job& finishedJob) {
  if (finishedJob.result != DriveClient::Result::OK) {
    recordFailure(finishedJob);
    fail(finishedJob.result == DriveClient::Result::NOT_SHARED ? tr(STR_DRIVE_NOT_SHARED)
                                                               : tr(STR_DRIVE_CONNECTION_FAILED));
    return;
  }

  downloadedIds = loadDownloadedIds();
  std::vector<DriveFile> newBooks;
  int unsupported = 0;
  for (const auto& file : finishedJob.files) {
    if (!DriveFolder::isSupportedBook(file.name)) {
      unsupported++;
    } else if (downloadedIds.count(file.id) == 0 && !Storage.exists(destinationFor(file.name).c_str())) {
      newBooks.push_back(file);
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

void DriveBooksActivity::prepareDownload() {
  const DriveFile& book = queue[queueIndex];
  const std::string destPath = destinationFor(book.name);
  // Two files in the folder can have the same name. Keep the first.
  if (Storage.exists(destPath.c_str())) {
    advanceQueue(DriveClient::Result::OK, true);
    return;
  }
  prepareJob();
  job->book = book;
  job->destPath = destPath;
  logLine("download book");
}

void DriveBooksActivity::onDownloaded(const Job& finishedJob) {
  if (finishedJob.result != DriveClient::Result::OK) recordFailure(finishedJob);
  if (finishedJob.result == DriveClient::Result::FILE_ERROR) {
    fail(tr(STR_DRIVE_SD_ERROR));
    return;
  }
  if (finishedJob.result == DriveClient::Result::OK) {
    rememberDownloadedId(finishedJob.book.id);
    // An older book with the same path may have left its cache behind.
    if (FsHelpers::hasEpubExtension(finishedJob.destPath)) Epub(finishedJob.destPath, "/.crosspoint").clearCache();
  }
  advanceQueue(finishedJob.result, false);
}

void DriveBooksActivity::advanceQueue(const DriveClient::Result result, const bool alreadyThere) {
  bool finished = false;
  {
    RenderLock lock(*this);
    if (result != DriveClient::Result::OK) {
      failedCount++;
      // Without Wi-Fi the rest would fail too, each after a long wait.
      if (WiFi.status() != WL_CONNECTED) {
        failedCount += static_cast<int>(queue.size() - queueIndex - 1);
        stopped = true;
      }
    } else if (!alreadyThere) {
      const std::string& name = queue[queueIndex].name;
      addedNames.push_back(name.substr(0, name.rfind('.')));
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
    if (state == State::DOWNLOADING) {
      // Stay to show which books were added before this one.
      cancelJob();
      stopped = true;
      setState(State::DONE);
      logLine("cancelled");
    } else {
      finish();
    }
    return;
  }

  if (isBusy()) {
    if (!job) prepareDownload();
    if (job) pollJob();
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
      GUI.drawProgressBar(renderer, Rect{metrics.contentSidePadding, y, contentWidth, metrics.progressBarHeight},
                          std::max(progressPercent, 0), 100);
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
        drawLines(y, UI_10_FONT_ID, failureDetails.c_str());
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
      drawLines(y, UI_10_FONT_ID, failureDetails.c_str());
      confirmLabel = tr(STR_RETRY);
      break;
  }

  const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
