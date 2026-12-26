#pragma once

#include <string>

namespace DefinitionText {

// Appends a definition to out as lines of plain text. For HTML and other markup, tags are dropped, list items are
// numbered or bulleted, entities are decoded, and lines made from <h1> to <h6> start with headingMark.
void append(const std::string& definition, bool markup, char headingMark, std::string& out);

}  // namespace DefinitionText
