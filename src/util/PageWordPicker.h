#pragma once

#include <Epub/Page.h>

#include <string>
#include <vector>

struct PickedWord {
  struct Box {
    int x;
    int y;
    int width;
    int height;
  };
  // What to look up, best first. A word that was split over two lines is joined again.
  std::vector<std::string> spellings;
  // Where the word is on the page: one box, or two if it is split over two lines.
  std::vector<Box> boxes;
};

// Finds the word at a point on a page. The point and the boxes are relative to the page's text area.
// Returns false if there is no word close to the point.
bool pickWord(const Page& page, const GfxRenderer& renderer, int fontId, int x, int y, PickedWord& picked);
