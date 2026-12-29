#pragma once
#include <cstdint>
#include <string>

/// Draws text that the bitmap fonts have no glyphs for: Kannada, Devanagari, Telugu, Tamil, Malayalam and
/// Bengali, which need their letters joined and reordered, plus Greek, phonetic letters and symbols.
/// Glyphs are rasterised from embedded TrueType fonts at whatever size the surrounding text uses.
/// All functions are safe to call from any task.
namespace FallbackText {

struct Glyph {
  const uint8_t* bitmap;  ///< 2 bits per pixel, packed like the built-in fonts. Valid during the callback only.
  uint16_t width;
  uint16_t height;
  int16_t left;  ///< From the start of the run to the bitmap's left edge, in pixels
  int16_t top;   ///< From the baseline up to the bitmap's top edge, in pixels
};

using DrawGlyph = void (*)(void* ctx, const Glyph& glyph);

/// True for scripts that must always go through shaping, even if a font has the single letters.
constexpr bool isShapedScript(const uint32_t cp) {
  return (cp >= 0x0900 && cp <= 0x09FF) ||  // Devanagari, Bengali
         (cp >= 0x0B80 && cp <= 0x0BFF) ||  // Tamil
         (cp >= 0x0C00 && cp <= 0x0CFF) ||  // Telugu, Kannada
         (cp >= 0x0D00 && cp <= 0x0D7F) ||  // Malayalam
         (cp >= 0x1CD0 && cp <= 0x1CFF) ||  // Vedic signs, shared by all of them
         (cp >= 0xA8E0 && cp <= 0xA8FF);    // More Vedic signs
}

/// Zero-width joiner and non-joiner: they belong to the shaped run around them.
constexpr bool isJoiner(const uint32_t cp) { return cp == 0x200C || cp == 0x200D; }

/// Sets the language of the text (a tag such as "mr" or "mr-IN"), or none with an empty tag. Only Marathi makes a
/// difference: it writes some Devanagari letters differently from Hindi, which also changes their widths.
void setLanguage(const std::string& tag);

/// False if a line must not be broken between these two characters of a shaped script.
bool canBreakBetween(uint32_t left, uint32_t right);

/// True if an embedded font has a glyph for this codepoint.
bool covers(uint32_t cp);

/// Width of the UTF-8 text [begin, end) in 12.4 fixed-point pixels.
int32_t measure(const char* begin, const char* end, uint16_t pixelsPerEm);

/// Calls drawGlyph for every visible glyph of [begin, end), and returns the same width as measure().
int32_t draw(const char* begin, const char* end, uint16_t pixelsPerEm, DrawGlyph drawGlyph, void* ctx);

}  // namespace FallbackText
