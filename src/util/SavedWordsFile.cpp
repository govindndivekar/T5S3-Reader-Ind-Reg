#include "SavedWordsFile.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>

#include <ctime>
#include <string>

namespace {
constexpr const char* PATH = "/.crosspoint/savedwords.txt";
constexpr const char* NEW_PATH = "/.crosspoint/savedwords.new";
}  // namespace

bool SavedWordsFile::load(SavedWords& words) {
  // Only the new file is there if the power failed between the last two steps of save().
  const char* path = Storage.exists(PATH) ? PATH : NEW_PATH;
  std::string text;
  if (Storage.exists(path)) {
    HalFile file;
    if (!Storage.openFileForRead("WORDS", path, file)) return false;
    text.resize(file.size());
    if (!text.empty() && file.read(&text[0], text.size()) != static_cast<int>(text.size())) {
      LOG_ERR("WORDS", "Could not read %s", path);
      return false;
    }
  }
  words.load(text);
  return true;
}

bool SavedWordsFile::save(const SavedWords& words) {
  const std::string text = words.save();
  Storage.mkdir("/.crosspoint");
  bool written = false;
  {
    HalFile file;
    written = Storage.openFileForWrite("WORDS", NEW_PATH, file) &&
              file.write(text.data(), text.size()) == text.size() && file.close();
  }
  // The old file goes only once the new one is complete.
  if (!written || (Storage.exists(PATH) && !Storage.remove(PATH)) || !Storage.rename(NEW_PATH, PATH)) {
    LOG_ERR("WORDS", "Could not save the words");
    return false;
  }
  return true;
}

int32_t SavedWordsFile::getToday() {
  uint8_t hour, minute;
  halClock.getTime(hour, minute);  // sets the system time from the clock chip if needed
  if (!halClock.isSystemTimeValid()) return SavedWords::NO_CLOCK;
  const time_t now = time(nullptr);
  tm localTime = {};
  return localtime_r(&now, &localTime) ? SavedWords::getDay(localTime) : SavedWords::NO_CLOCK;
}
