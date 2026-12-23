// SPDX-License-Identifier: MPL-2.0
/* The car's mileage, from iDrive's car data. Beside it only the speed is read,
 * to tell that values still come (feed.hpp).
 *
 * driving.odometer, {"odometer":<n>}: the total in whole kilometres, whatever
 * unit the car shows. NBT Manager lists it without a unit; this is what other
 * projects found in cars (docs/compatibility.md). */
#ifndef GARAGE_APP_CAR_HPP
#define GARAGE_APP_CAR_HPP

#include <stdint.h>
#include <string.h>

#include "core/distance.hpp"

namespace garage {

/* `{"<key>":<whole number>}` and nothing else. */
inline bool parse_car_number(const char* value, const char* key, uint32_t* out) {
  const size_t n = strlen(key);
  if (strncmp(value, "{\"", 2) || strncmp(value + 2, key, n) || strncmp(value + 2 + n, "\":", 2))
    return false;
  const char* p = value + 4 + n;
  if (*p < '0' || *p > '9' || (*p == '0' && p[1] != '}')) return false;
  uint64_t v = 0;
  for (; *p >= '0' && *p <= '9'; ++p) {
    v = v * 10 + static_cast<unsigned>(*p - '0');
    if (v > 0xffffffffu) return false;
  }
  if (p[0] != '}' || p[1]) return false;
  *out = static_cast<uint32_t>(v);
  return true;
}

/* A total counts once two looks in a row agree on it: a single odd value while
 * the car wakes up is never taken. A bus that has no value gives 0 or the
 * field's highest number. NBT Manager passes on changes only, so the same
 * total for hours is right as long as it can be read. After kLostLooks in a row
 * that confirmed none, because nothing could be read, it was no total, or the
 * values did not agree, the last one is no longer the car's word. The book keeps the last one, with
 * its date. */
class Odometer {
 public:
  static const uint32_t kMostKm = 2000000;
  static const unsigned kLostLooks = 5;
  Odometer() : seen_(0), km_(0), lost_(0) {}

  /* One look, about once a second; NULL when nothing could be read. */
  void sample(const char* value) {
    uint32_t km;
    if (!value || !parse_car_number(value, "odometer", &km) || !km || km > kMostKm) {
      km = 0;
    }
    if (km && seen_ && km >= seen_ && km - seen_ <= 2) {
      km_ = km;
      lost_ = 0;
    } else if (lost_ < kLostLooks && ++lost_ == kLostLooks) {
      km_ = 0;
    }
    seen_ = km;
  }
  Reading reading() const {
    return km_ ? Reading::at(static_cast<Mm>(km_) * kMmPerKm) : Reading::none();
  }
  void forget() { *this = Odometer(); }

 private:
  uint32_t seen_, km_;
  unsigned lost_;
};

}  // namespace garage

#endif
