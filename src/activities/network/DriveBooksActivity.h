#pragma once

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "network/DriveClient.h"

/**
 * "Get New Books": joins Wi-Fi and downloads every book in the shared Google Drive folder
 * that this reader has not downloaded before.
 *
 * The network calls run on their own task, so the screen and the Cancel button keep working during them.
 */
class DriveBooksActivity final : public Activity {
 public:
  explicit DriveBooksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("DriveBooks", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return isBusy(); }
  bool supportsGlobalMenu() const override { return !isBusy(); }

 private:
  struct Job;
  enum class State { NO_LINK, WIFI_SELECTION, LISTING, DOWNLOADING, DONE, ERROR };

  State state = State::WIFI_SELECTION;
  std::string folderId;
  std::string errorMessage;
  std::string failureDetails;  // for a photo of the screen when someone reports a problem

  std::shared_ptr<Job> job;  // shared with the network task, which may outlive this activity
  unsigned long lastProgressAt = 0;
  DriveClient::Step lastStep = DriveClient::Step::LOOKUP;
  size_t lastDownloaded = 0;

  std::set<std::string> downloadedIds;
  std::vector<DriveFile> queue;
  size_t queueIndex = 0;
  int progressPercent = -1;  // -1 while the size is unknown

  std::vector<std::string> addedNames;
  int failedCount = 0;
  int unsupportedCount = 0;
  bool stopped = false;

  void connect();
  void startListing();
  void prepareJob();
  void prepareDownload();
  void pollJob();
  void cancelJob();
  void onListed(const Job& finishedJob);
  void onDownloaded(const Job& finishedJob);
  void advanceQueue(DriveClient::Result result, bool alreadyThere);
  void setState(State newState);
  void fail(const char* message);
  void logLine(const char* what, const Job* loggedJob = nullptr) const;
  void recordFailure(const Job& failedJob);
  bool isBusy() const { return state == State::LISTING || state == State::DOWNLOADING; }
  void drawLines(int& y, int fontId, const char* text, bool bold = false) const;
};
