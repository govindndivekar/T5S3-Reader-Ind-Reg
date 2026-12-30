#pragma once

#include <EpdFontFamily.h>

#include <string>
#include <vector>

#include "Dictionary.h"

class GfxRenderer;

// A dictionary answer, ready to be shown.
struct WordMeaning {
  struct Line {
    std::string text;
    bool heading;
    EpdFontFamily::Style getStyle() const { return heading ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR; }
  };

  bool found = false;
  std::string headword;     // or the first spelling, if nothing was found
  std::vector<Line> lines;  // wrapped to the given width; says what went wrong if nothing was found

  static WordMeaning lookUp(const Dictionary& dictionary, const std::vector<std::string>& spellings,
                            const GfxRenderer& renderer, int fontId, int width);
};
