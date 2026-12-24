// SPDX-License-Identifier: MPL-2.0
/* The time the car itself shows, from iDrive's car data. The head unit's own
 * clock may run in another time zone: a job of the evening would get the date
 * of tomorrow.
 *
 * vehicle.time, {"time":{"hour":..,"minute":..,"second":..,"date":..,
 * "month":..,"weekday":..,"year":..}}, as NBT Manager lists it. It has not been
 * seen in a car yet. So it only ever moves the head unit's time by up to a day,
 * the most that time zones do: a value that means something else, or a clock
 * nobody set, changes nothing. */
#ifndef GARAGE_APP_CAR_CLOCK_HPP
#define GARAGE_APP_CAR_CLOCK_HPP

#include <stdint.h>
#include <string.h>

#include "core/date.hpp"

namespace garage {

static const int64_t kDaySeconds = 86400;

class CarClock {
 public:
  CarClock() : sequence_(0), at_(0), seconds_(0), sequenced_(false), known_(false) {}

  /* One look; `value` is NULL when nothing could be read. What was there before
   * the first look can be hours old: only a value that comes later counts. */
  void sample(const char* value, uint64_t sequence, uint64_t now) {
    if (!value) return;
    const bool fresh = sequenced_ && sequence != sequence_;
    sequenced_ = true;
    sequence_ = sequence;
    int64_t seconds;
    if (!fresh) return;
    known_ = parse(value, &seconds);
    if (!known_) return;
    seconds_ = seconds;
    at_ = now;
  }
  /* The time to go by: the car's, when it is within a day of the head unit's
   * `system`, else that. Both are local seconds since 1970. */
  int64_t time(int64_t system, uint64_t now) const {
    if (!known_ || now < at_) return system;
    const int64_t car = seconds_ + static_cast<int64_t>((now - at_) / 1000);
    const int64_t apart = car - system;
    return apart <= kDaySeconds && apart >= -kDaySeconds ? car : system;
  }
  void forget() { *this = CarClock(); }

  static bool parse(const char* p, int64_t* out) {
    static const char* const kKeys[] = {
        "{\"time\":{\"hour\":", ",\"minute\":",  ",\"second\":", ",\"date\":",
        ",\"month\":",          ",\"weekday\":", ",\"year\":"};
    int v[7];
    for (int i = 0; i < 7; ++i) {
      const size_t n = strlen(kKeys[i]);
      if (strncmp(p, kKeys[i], n)) return false;
      p += n;
      const bool minus = i == 5 && *p == '-';  // the weekday, used for nothing
      if (minus) ++p;
      if (*p < '0' || *p > '9') return false;
      for (v[i] = 0; *p >= '0' && *p <= '9'; ++p)
        if ((v[i] = v[i] * 10 + (*p - '0')) > 65535) return false;
    }
    if (strcmp(p, "}}")) return false;
    const Civil c = {v[6], v[4], v[3]};
    if (v[0] > 23 || v[1] > 59 || v[2] > 59 || !civil_valid(c)) return false;
    *out = days_from_civil(c) * kDaySeconds + v[0] * 3600 + v[1] * 60 + v[2];
    return true;
  }

 private:
  uint64_t sequence_, at_;
  int64_t seconds_;
  bool sequenced_, known_;
};

}  // namespace garage

#endif
