// SPDX-License-Identifier: MPL-2.0
/* Civil dates as day numbers (days since 1970-01-01), without a time of day
 * or a time zone. An unknown date is `known == false`, never a stored zero. */
#ifndef GARAGE_CORE_DATE_HPP
#define GARAGE_CORE_DATE_HPP

#include <stdint.h>

namespace garage {

struct Civil {
  int year, month, day;  // month 1-12, day 1-31
};

struct Date {
  bool known;
  int32_t day;  // meaningful only when known

  static Date none() {
    const Date d = {false, 0};
    return d;
  }
  static Date at(int32_t day) {
    const Date d = {true, day};
    return d;
  }
};

/* The dates the book accepts. */
static const int kMinYear = 1950, kMaxYear = 2099;

bool leap_year(int year);
int days_in_month(int year, int month);  // 0 for a month out of range
bool civil_valid(const Civil& c);
int32_t days_from_civil(const Civil& c);  // c valid
Civil civil_from_days(int32_t day);
bool day_in_range(int32_t day);  // within kMinYear..kMaxYear
/* `months` later, the day clamped to the end of the month: 31 January plus one
 * month is the last day of February. */
int32_t add_months(int32_t day, unsigned months);

}  // namespace garage

#endif
