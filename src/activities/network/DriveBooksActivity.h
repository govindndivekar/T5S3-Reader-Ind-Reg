#pragma once

#include <set>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "network/DriveClient.h"

/**
 * "Get New Books": joins Wi-Fi and downloads every book in the shared Google Drive folder
 * that this reader has not downloaded before.
 */
class DriveBooksActivity final : public Activity {
 public:
  explicit DriveBooksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("DriveBooks", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class State { NO_LINK, WIFI_SELECTION, LISTING, DOWNLOADING, DONE, ERROR };

  State state = State::WIFI_SELECTION;
  unsigned long stateChangedAt = 0;
  std::string folderId;
  std::string errorMessage;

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
  void listFolder();
  void downloadNext();
  void setState(State newState);
  void fail(const char* message);
  bool cancelRequested();
  void drawLines(int& y, int fontId, const char* text, bool bold = false) const;
};
