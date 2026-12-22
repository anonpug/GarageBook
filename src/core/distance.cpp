// SPDX-License-Identifier: MPL-2.0
#include "core/distance.hpp"

namespace garage {

bool to_mm(int32_t units, Unit unit, Mm* out) {
  if (units < 0 || units > kMaxUnits) return false;
  *out = static_cast<Mm>(units) * mm_per(unit);
  return true;
}

int32_t to_units(Mm mm, Unit unit) {
  const Mm per = mm_per(unit);
  return static_cast<int32_t>(mm >= 0 ? (mm + per / 2) / per : -((-mm + per / 2) / per));
}

int32_t to_units_down(Mm mm, Unit unit) {
  return static_cast<int32_t>(mm / mm_per(unit));
}

}  // namespace garage
