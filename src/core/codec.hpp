// SPDX-License-Identifier: MPL-2.0
/* The book as bytes (docs/storage.md): little-endian, field by field, with a
 * version, a length and a checksum over everything. Nothing is taken from a
 * file until all of it has been checked. */
#ifndef GARAGE_CORE_CODEC_HPP
#define GARAGE_CORE_CODEC_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/book.hpp"

namespace garage {

static const uint16_t kSchema = 2;
/* The most any version writes. */
static const size_t kMaxFile = 512 * 1024;

enum Decoded {
  kDecoded,
  kCorrupt,  // cut short, changed, or breaking a rule of the book
  kNewer,    // whole, but written by a newer GarageBook
};

uint32_t crc32(const void* data, size_t size);
/* How many bytes encode() writes. */
size_t encoded_size(const Book& book);
/* `out` holds encoded_size(); returns what was written, 0 when `room` is short. */
size_t encode(const Book& book, uint8_t* out, size_t room);
/* `book` (init() done) holds the decoded book on kDecoded; an empty one else. */
Decoded decode(const uint8_t* data, size_t size, Book* book);

}  // namespace garage

#endif
