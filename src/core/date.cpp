// SPDX-License-Identifier: MPL-2.0
#include "core/date.hpp"

namespace garage {

bool leap_year(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int days_in_month(int year, int month) {
  static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  return month == 2 && leap_year(year) ? 29 : kDays[month - 1];
}

bool civil_valid(const Civil& c) {
  return c.year >= kMinYear && c.year <= kMaxYear && c.month >= 1 && c.month <= 12 && c.day >= 1 &&
         c.day <= days_in_month(c.year, c.month);
}

/* The proleptic Gregorian calendar in eras of 400 years that start on 1 March. */
int32_t days_from_civil(const Civil& c) {
  const int y = c.month <= 2 ? c.year - 1 : c.year;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (c.month + (c.month > 2 ? -3 : 9)) + 2) / 5 + c.day - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

Civil civil_from_days(int32_t day) {
  const int32_t z = day + 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int32_t doe = z - era * 146097;
  const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int32_t mp = (5 * doy + 2) / 153;
  Civil c;
  c.day = doy - (153 * mp + 2) / 5 + 1;
  c.month = mp < 10 ? mp + 3 : mp - 9;
  c.year = yoe + era * 400 + (c.month <= 2 ? 1 : 0);
  return c;
}

bool day_in_range(int32_t day) {
  const Civil first = {kMinYear, 1, 1}, last = {kMaxYear, 12, 31};
  return day >= days_from_civil(first) && day <= days_from_civil(last);
}

int32_t add_months(int32_t day, unsigned months) {
  Civil c = civil_from_days(day);
  const int total = c.year * 12 + (c.month - 1) + static_cast<int>(months);
  c.year = total / 12;
  c.month = total % 12 + 1;
  const int last = days_in_month(c.year, c.month);
  if (c.day > last) c.day = last;
  return days_from_civil(c);
}

}  // namespace garage
