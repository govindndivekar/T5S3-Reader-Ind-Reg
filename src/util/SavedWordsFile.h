#pragma once

#include <SavedWords.h>

// Keeps the saved words on the SD card.
namespace SavedWordsFile {

// Returns false if there is a file that could not be read. It must not be written then, or the words are lost.
bool load(SavedWords& words);

bool save(const SavedWords& words);

// Today for the revision plan, or SavedWords::NO_CLOCK.
int32_t getToday();

}  // namespace SavedWordsFile
