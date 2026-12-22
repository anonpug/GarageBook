// SPDX-License-Identifier: MPL-2.0
/* Today's date, when the head unit's clock can be believed. */
#ifndef GARAGE_APP_TODAY_HPP
#define GARAGE_APP_TODAY_HPP

#include "core/book.hpp"

namespace garage {

/* `day` is the system clock's date. Not believed when it lies before this
 * version was made, long after it, or before a date already in the book of
 * car `profile`: what is wrong in another car's says nothing about this one. (A
 * day's slack: the clock may run on UTC while the owner's date is local.) The
 * date of a mileage read from the car, or of a new odometer, is this same
 * clock's: it proves nothing,
 * and a clock that was once ahead must not rule out the right date for good. */
inline Date believe_today(int32_t day, const Book& book, uint8_t profile) {
  const Civil made = {2026, 12, 1};
  const int32_t first = days_from_civil(made);
  if (day < first || day > first + 366 * 25) return Date::none();
  for (uint32_t i = 0; i < book.event_count(); ++i) {
    const Event& e = book.event(i);
    if (e.profile == profile && e.kind != kOdometerEvent && book.current(i) && e.date.known &&
        e.date.day > day + 1)
      return Date::none();
  }
  const Profile& p = book.config.profiles[profile];
  if (p.odo_source == kFromOwner && p.odo_date.known && p.odo_date.day > day + 1)
    return Date::none();
  return Date::at(day);
}

}  // namespace garage

#endif
