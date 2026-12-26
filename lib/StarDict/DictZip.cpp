#include "DictZip.h"

#include <InflateReader.h>

#include <algorithm>
#include <memory>
#include <new>
#include <vector>

namespace {

struct ChunkTable {
  uint32_t dataStart = 0;
  uint32_t chunkLength = 0;         // uncompressed bytes in each chunk but the last
  std::vector<uint8_t> chunkSizes;  // compressed sizes, 16-bit little endian
  uint32_t compressedSize(const size_t i) const { return chunkSizes[2 * i] | (chunkSizes[2 * i + 1] << 8); }
  size_t count() const { return chunkSizes.size() / 2; }
};

uint32_t readLe16(const uint8_t* p) { return p[0] | (p[1] << 8); }

bool skipString(HalFile& file) {
  int c;
  while ((c = file.read()) > 0) {
  }
  return c == 0;
}

bool readTable(HalFile& file, ChunkTable& table) {
  enum : uint8_t { HAS_CRC = 2, HAS_EXTRA = 4, HAS_NAME = 8, HAS_COMMENT = 16 };
  uint8_t header[12];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header))) return false;
  if (header[0] != 0x1F || header[1] != 0x8B || header[2] != 8 || !(header[3] & HAS_EXTRA)) return false;

  std::vector<uint8_t> extra(readLe16(header + 10));
  if (file.read(extra.data(), extra.size()) != static_cast<int>(extra.size())) return false;
  for (size_t at = 0; at + 4 <= extra.size();) {
    const size_t length = readLe16(&extra[at + 2]);
    const size_t body = at + 4;
    if (body + length > extra.size()) return false;
    if (extra[at] == 'R' && extra[at + 1] == 'A' && length >= 6) {
      table.chunkLength = readLe16(&extra[body + 2]);
      const size_t count = readLe16(&extra[body + 4]);
      if (6 + 2 * count > length) return false;
      table.chunkSizes.assign(extra.begin() + body + 6, extra.begin() + body + 6 + 2 * count);
    }
    at = body + length;
  }
  if (table.chunkLength == 0) return false;

  if ((header[3] & HAS_NAME) && !skipString(file)) return false;
  if ((header[3] & HAS_COMMENT) && !skipString(file)) return false;
  table.dataStart = file.position() + ((header[3] & HAS_CRC) ? 2 : 0);
  return true;
}

// The callback gets only the uzlib state, so the reader must be the first member. See InflateReader.h.
struct ChunkSource {
  InflateReader reader;
  HalFile* file;
  uint32_t remaining;
  uint8_t buffer[2048];
};

int readMore(uzlib_uncomp* state) {
  auto* source = reinterpret_cast<ChunkSource*>(state);
  const uint32_t wanted = std::min<uint32_t>(source->remaining, sizeof(source->buffer));
  if (wanted == 0 || source->file->read(source->buffer, wanted) != static_cast<int>(wanted)) return -1;
  source->remaining -= wanted;
  state->source = source->buffer + 1;
  state->source_limit = source->buffer + wanted;
  return source->buffer[0];
}

}  // namespace

bool DictZip::read(HalFile& file, uint32_t offset, uint8_t* out, uint32_t size) {
  ChunkTable table;
  if (!readTable(file, table)) return false;
  std::unique_ptr<ChunkSource> source(new (std::nothrow) ChunkSource());
  if (!source) return false;

  size_t chunk = offset / table.chunkLength;
  uint32_t skip = offset % table.chunkLength;
  if (chunk >= table.count()) return false;
  uint32_t start = table.dataStart;
  for (size_t i = 0; i < chunk; ++i) start += table.compressedSize(i);

  while (size > 0) {
    if (chunk >= table.count() || !file.seekSet(start)) return false;
    source->file = &file;
    source->remaining = table.compressedSize(chunk);
    if (!source->reader.init(true)) return false;
    source->reader.setReadCallback(readMore);

    uint8_t discard[256];
    for (uint32_t left = skip; left > 0;) {
      const uint32_t count = std::min<uint32_t>(left, sizeof(discard));
      if (!source->reader.read(discard, count)) return false;
      left -= count;
    }
    const uint32_t count = std::min(size, table.chunkLength - skip);
    if (!source->reader.read(out, count)) return false;

    out += count;
    size -= count;
    skip = 0;
    start += table.compressedSize(chunk++);
  }
  return true;
}
