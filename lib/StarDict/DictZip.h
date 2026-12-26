#pragma once

#include <HalStorage.h>

#include <cstdint>

// Random access to dictzip (.dict.dz) files: gzip with a table of separately compressed chunks in the header.
namespace DictZip {

// Reads size bytes of the uncompressed data, starting at offset.
bool read(HalFile& file, uint32_t offset, uint8_t* out, uint32_t size);

}  // namespace DictZip
