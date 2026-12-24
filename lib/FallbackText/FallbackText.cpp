#include "FallbackText.h"

#include <Utf8.h>
#include <hb-ot.h>
#include <hb.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <unordered_map>

#include "FallbackFonts.h"

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace {

// Everything here can live in PSRAM, which keeps the scarce internal RAM free for Wi-Fi and tasks.
void* bigAlloc(const size_t size) {
#ifdef ESP_PLATFORM
  if (void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM)) return p;
#endif
  return malloc(size);
}

void* bigRealloc(void* ptr, const size_t size) {
#ifdef ESP_PLATFORM
  if (void* p = heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM)) return p;
#endif
  return realloc(ptr, size);
}

}  // namespace

extern "C" {
void* hb_malloc_impl(size_t size) { return bigAlloc(size); }
void* hb_calloc_impl(size_t count, size_t size) {
  if (size != 0 && count > SIZE_MAX / size) return nullptr;
  void* p = bigAlloc(count * size);
  if (p) memset(p, 0, count * size);
  return p;
}
void* hb_realloc_impl(void* ptr, size_t size) {
  if (size == 0) {
    free(ptr);
    return nullptr;
  }
  return bigRealloc(ptr, size);
}
void hb_free_impl(void* ptr) { free(ptr); }
}

#define STBTT_malloc(size, ctx) ((void)(ctx), bigAlloc(size))
#define STBTT_free(ptr, ctx) ((void)(ctx), free(ptr))
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

namespace {

enum FontIndex : uint8_t { KANNADA, DEVANAGARI, LETTERS, SYMBOLS, FONT_COUNT, NO_FONT = FONT_COUNT };

struct Face {
  stbtt_fontinfo info;
  hb_font_t* shaper = nullptr;  // only for the scripts that need shaping
  hb_script_t script = HB_SCRIPT_INVALID;
};

struct FreeDeleter {
  void operator()(uint8_t* p) const { free(p); }
};

struct CachedGlyph {
  std::unique_ptr<uint8_t, FreeDeleter> bitmap;
  uint16_t width = 0;
  uint16_t height = 0;
  int16_t left = 0;
  int16_t top = 0;
};

constexpr size_t GLYPH_CACHE_LIMIT = 256 * 1024;

std::mutex mutex;
bool initialised = false;
bool ready = false;
Face faces[FONT_COUNT];
hb_buffer_t* buffer = nullptr;
std::unordered_map<uint32_t, CachedGlyph> glyphCache;
size_t glyphCacheBytes = 0;

bool addShaper(Face& face, const uint8_t* data, const size_t size, const hb_script_t script) {
  hb_blob_t* blob =
      hb_blob_create(reinterpret_cast<const char*>(data), size, HB_MEMORY_MODE_READONLY, nullptr, nullptr);
  hb_face_t* hbFace = hb_face_create(blob, 0);
  hb_blob_destroy(blob);
  hb_face_make_immutable(hbFace);
  face.shaper = hb_font_create(hbFace);
  hb_face_destroy(hbFace);
  face.script = script;
  return face.shaper != hb_font_get_empty();
}

// Caller holds the mutex.
bool ensureReady() {
  if (initialised) return ready;
  initialised = true;
  buffer = hb_buffer_create();
  ready = hb_buffer_allocation_successful(buffer) && stbtt_InitFont(&faces[KANNADA].info, kKannadaFont, 0) &&
          stbtt_InitFont(&faces[DEVANAGARI].info, kDevanagariFont, 0) &&
          stbtt_InitFont(&faces[LETTERS].info, kLettersFont, 0) &&
          stbtt_InitFont(&faces[SYMBOLS].info, kSymbolsFont, 0) &&
          addShaper(faces[KANNADA], kKannadaFont, sizeof(kKannadaFont), HB_SCRIPT_KANNADA) &&
          addShaper(faces[DEVANAGARI], kDevanagariFont, sizeof(kDevanagariFont), HB_SCRIPT_DEVANAGARI);
  return ready;
}

bool fontHas(const FontIndex font, const uint32_t cp) { return stbtt_FindGlyphIndex(&faces[font].info, cp) != 0; }

// Chooses the font for one codepoint. Marks, dandas and joiners stay with the script before them.
FontIndex fontFor(const uint32_t cp, const FontIndex previous) {
  const bool afterShaped = previous == KANNADA || previous == DEVANAGARI;
  if (afterShaped && (FallbackText::isJoiner(cp) || cp == 0x0964 || cp == 0x0965) && fontHas(previous, cp)) {
    return previous;
  }
  if (cp >= 0x0C80 && cp <= 0x0CFF) return fontHas(KANNADA, cp) ? KANNADA : NO_FONT;
  if (FallbackText::isShapedScript(cp)) return fontHas(DEVANAGARI, cp) ? DEVANAGARI : NO_FONT;
  if (fontHas(LETTERS, cp)) return LETTERS;
  if (fontHas(SYMBOLS, cp)) return SYMBOLS;
  return NO_FONT;
}

const CachedGlyph* rasterise(const FontIndex font, const uint32_t glyphId, const uint16_t pixelsPerEm) {
  const uint32_t key = (static_cast<uint32_t>(font) << 28) | (static_cast<uint32_t>(pixelsPerEm) << 16) | glyphId;
  const auto found = glyphCache.find(key);
  if (found != glyphCache.end()) return &found->second;

  const stbtt_fontinfo& info = faces[font].info;
  const float scale = stbtt_ScaleForMappingEmToPixels(&info, pixelsPerEm);
  int x0, y0, x1, y1;
  stbtt_GetGlyphBitmapBox(&info, glyphId, scale, scale, &x0, &y0, &x1, &y1);

  CachedGlyph glyph;
  const int width = x1 - x0;
  const int height = y1 - y0;
  if (width > 0 && height > 0) {
    const size_t pixels = static_cast<size_t>(width) * height;
    const size_t packedSize = (pixels + 3) / 4;
    std::unique_ptr<uint8_t, FreeDeleter> gray(static_cast<uint8_t*>(bigAlloc(pixels)));
    glyph.bitmap.reset(static_cast<uint8_t*>(bigAlloc(packedSize)));
    if (!gray || !glyph.bitmap) return nullptr;

    memset(gray.get(), 0, pixels);
    stbtt_MakeGlyphBitmap(&info, gray.get(), width, height, width, scale, scale, glyphId);

    // Same four levels as fontconvert.py: the top two bits of the coverage.
    memset(glyph.bitmap.get(), 0, packedSize);
    for (size_t i = 0; i < pixels; ++i) {
      glyph.bitmap.get()[i >> 2] |= (gray.get()[i] >> 6) << ((3 - (i & 3)) * 2);
    }
    glyph.width = width;
    glyph.height = height;
    glyph.left = x0;
    glyph.top = -y0;

    if (glyphCacheBytes + packedSize > GLYPH_CACHE_LIMIT) {
      glyphCache.clear();
      glyphCacheBytes = 0;
    }
    glyphCacheBytes += packedSize;
  }
  return &(glyphCache[key] = std::move(glyph));
}

// Positions are in 26.6 fixed-point pixels.
constexpr int roundToPixel(const int32_t value) { return (value + 32) >> 6; }

void emitGlyph(const FontIndex font, const uint32_t glyphId, const uint16_t pixelsPerEm, const int32_t x,
               const int32_t y, const FallbackText::DrawGlyph drawGlyph, void* ctx) {
  const CachedGlyph* cached = rasterise(font, glyphId, pixelsPerEm);
  if (!cached || !cached->bitmap) return;
  const FallbackText::Glyph glyph{cached->bitmap.get(), cached->width, cached->height,
                                  static_cast<int16_t>(roundToPixel(x) + cached->left),
                                  static_cast<int16_t>(roundToPixel(y) + cached->top)};
  drawGlyph(ctx, glyph);
}

// Lays out a stretch of text that uses a single font, and returns the pen position after it.
int32_t layoutSpan(const FontIndex font, const char* begin, const char* end, const uint16_t pixelsPerEm, int32_t penX,
                   const FallbackText::DrawGlyph drawGlyph, void* ctx) {
  Face& face = faces[font];
  if (!face.shaper) {
    const float scale = stbtt_ScaleForMappingEmToPixels(&face.info, pixelsPerEm) * 64.0f;
    const auto* p = reinterpret_cast<const unsigned char*>(begin);
    while (p < reinterpret_cast<const unsigned char*>(end)) {
      const int glyphId = stbtt_FindGlyphIndex(&face.info, utf8NextCodepoint(&p));
      if (drawGlyph) emitGlyph(font, glyphId, pixelsPerEm, penX, 0, drawGlyph, ctx);
      int advance = 0;
      stbtt_GetGlyphHMetrics(&face.info, glyphId, &advance, nullptr);
      penX += static_cast<int32_t>(advance * scale + 0.5f);
    }
    return penX;
  }

  hb_font_set_scale(face.shaper, pixelsPerEm * 64, pixelsPerEm * 64);
  hb_buffer_clear_contents(buffer);
  hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
  hb_buffer_set_script(buffer, face.script);
  hb_buffer_add_utf8(buffer, begin, end - begin, 0, end - begin);
  hb_shape(face.shaper, buffer, nullptr, 0);

  unsigned int count = 0;
  const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer, &count);
  const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer, &count);
  for (unsigned int i = 0; i < count; ++i) {
    if (drawGlyph) {
      emitGlyph(font, infos[i].codepoint, pixelsPerEm, penX + positions[i].x_offset, positions[i].y_offset, drawGlyph,
                ctx);
    }
    penX += positions[i].x_advance;
  }
  return penX;
}

}  // namespace

namespace FallbackText {

bool canBreakBetween(const uint32_t left, const uint32_t right) {
  if (!isShapedScript(left) || !(isShapedScript(right) || isJoiner(right))) return !isJoiner(left);
  if (isJoiner(right)) return false;
  // Conjuncts: a virama joins the consonants on both sides of it.
  if (left == 0x094D || left == 0x0CCD) return false;
  // Vowel signs, viramas and other marks belong to the letter before them.
  const bool devanagariMark = right <= 0x0903 || (right >= 0x093A && right <= 0x094F && right != 0x093D) ||
                              (right >= 0x0951 && right <= 0x0957) || right == 0x0962 || right == 0x0963 ||
                              (right >= 0xA8E0 && right <= 0xA8F1);
  const bool kannadaMark = (right >= 0x0C81 && right <= 0x0C83) ||
                           (right >= 0x0CBC && right <= 0x0CD6 && right != 0x0CBD) || right == 0x0CE2 ||
                           right == 0x0CE3 || right == 0x0CF3;
  const bool danda = right == 0x0964 || right == 0x0965;
  return !devanagariMark && !kannadaMark && !danda;
}

bool covers(const uint32_t cp) {
  std::lock_guard<std::mutex> lock(mutex);
  return ensureReady() && fontFor(cp, NO_FONT) != NO_FONT;
}

int32_t draw(const char* begin, const char* end, const uint16_t pixelsPerEm, const DrawGlyph drawGlyph, void* ctx) {
  std::lock_guard<std::mutex> lock(mutex);
  if (!ensureReady()) return 0;

  int32_t penX = 0;
  FontIndex spanFont = NO_FONT;
  const char* spanStart = begin;
  const char* p = begin;
  while (p < end) {
    const char* cpStart = p;
    const uint32_t cp = utf8NextCodepoint(reinterpret_cast<const uint8_t**>(&p));
    const FontIndex font = fontFor(cp, spanFont);
    if (font != spanFont) {
      if (spanFont != NO_FONT) penX = layoutSpan(spanFont, spanStart, cpStart, pixelsPerEm, penX, drawGlyph, ctx);
      spanFont = font;
      spanStart = cpStart;
    }
  }
  if (spanFont != NO_FONT) penX = layoutSpan(spanFont, spanStart, end, pixelsPerEm, penX, drawGlyph, ctx);
  return (penX + 2) >> 2;  // 26.6 to 12.4
}

int32_t measure(const char* begin, const char* end, const uint16_t pixelsPerEm) {
  return draw(begin, end, pixelsPerEm, nullptr, nullptr);
}

}  // namespace FallbackText
