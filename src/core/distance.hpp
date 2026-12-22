// SPDX-License-Identifier: MPL-2.0
/* Distances in whole millimetres: one mile is exactly 1,609,344 mm and one
 * kilometre 1,000,000 mm, so a reading typed in either unit is stored without
 * rounding and changing the unit setting never touches a record. Rounding
 * happens only when a distance is shown. */
#ifndef GARAGE_CORE_DISTANCE_HPP
#define GARAGE_CORE_DISTANCE_HPP

#include <stdint.h>

namespace garage {

typedef int64_t Mm;

enum Unit { kMiles, kKilometres };

static const Mm kMmPerMile = 1609344, kMmPerKm = 1000000;
/* The largest reading or interval the book takes, in the unit shown. */
static const int32_t kMaxUnits = 1999999;
static const Mm kMaxMm = static_cast<Mm>(kMaxUnits) * kMmPerMile;

/* A distance that may be unknown: never a stored zero. */
struct Reading {
  bool known;
  Mm mm;  // meaningful only when known

  static Reading none() {
    const Reading r = {false, 0};
    return r;
  }
  static Reading at(Mm mm) {
    const Reading r = {true, mm};
    return r;
  }
};

inline Mm mm_per(Unit unit) {
  return unit == kMiles ? kMmPerMile : kMmPerKm;
}
inline const char* unit_name(Unit unit) {
  return unit == kMiles ? "mi" : "km";
}

/* False when `units` is negative or above kMaxUnits. */
bool to_mm(int32_t units, Unit unit, Mm* out);
/* Whole units, rounded to the nearest: a reading as shown. */
int32_t to_units(Mm mm, Unit unit);
/* Whole units, rounded towards zero: a distance left or overdue, so that it
 * never looks closer to its threshold than one unit without being there. */
int32_t to_units_down(Mm mm, Unit unit);

}  // namespace garage

#endif
