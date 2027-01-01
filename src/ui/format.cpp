// SPDX-License-Identifier: MPL-2.0
#include "ui/format.hpp"

#include <stdio.h>

namespace garage {

const char* fmt_number(int32_t n, char* out, size_t size) {
  const char* sign = n < 0 ? "-" : "";
  const unsigned v = n < 0 ? 0u - static_cast<unsigned>(n) : static_cast<unsigned>(n);
  if (v >= 1000000)
    snprintf(out, size, "%s%u,%03u,%03u", sign, v / 1000000, v / 1000 % 1000, v % 1000);
  else if (v >= 1000)
    snprintf(out, size, "%s%u,%03u", sign, v / 1000, v % 1000);
  else
    snprintf(out, size, "%s%u", sign, v);
  return out;
}

const char* fmt_reading(const Reading& r, Unit unit, char* out, size_t size) {
  char n[16];
  if (!r.known)
    snprintf(out, size, "Unknown mileage");
  else
    snprintf(out, size, "%s %s", fmt_number(to_units(r.mm, unit), n, sizeof(n)), unit_name(unit));
  return out;
}

const char* fmt_span(Mm mm, Unit unit, char* out, size_t size) {
  char n[16];
  const Mm v = mm < 0 ? -mm : mm;
  if (v && v < mm_per(unit))
    snprintf(out, size, "under 1 %s", unit_name(unit));
  else
    snprintf(out, size, "%s %s", fmt_number(to_units_down(v, unit), n, sizeof(n)), unit_name(unit));
  return out;
}

const char* fmt_date(const Date& d, uint8_t format, char* out, size_t size) {
  if (!d.known) {
    snprintf(out, size, "Unknown date");
    return out;
  }
  const Civil c = civil_from_days(d.day);
  if (format == kDayFirst)
    snprintf(out, size, "%02d.%02d.%04d", c.day, c.month, c.year);
  else if (format == kIsoDate)
    snprintf(out, size, "%04d-%02d-%02d", c.year, c.month, c.day);
  else
    snprintf(out, size, "%02d/%02d/%04d", c.month, c.day, c.year);
  return out;
}

const char* fmt_days(int32_t days, char* out, size_t size) {
  const int d = static_cast<int>(days < 0 ? -days : days);
  if (d == 1)
    snprintf(out, size, "1 day");
  else if (d < 120)
    snprintf(out, size, "%d days", d);
  else if (d < 1096)
    snprintf(out, size, "%d months", d * 12 / 365);
  else
    snprintf(out, size, "%d years", d * 4 / 1461);
  return out;
}

const char* fmt_records(uint32_t n, char* out, size_t size) {
  snprintf(out, size, "%u record%s", static_cast<unsigned>(n), n == 1 ? "" : "s");
  return out;
}

const char* month_short(int month) {
  static const char* const kNames[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return month >= 1 && month <= 12 ? kNames[month - 1] : "?";
}

const char* status_name(Status s) {
  static const char* const kNames[] = {"Overdue", "Due",     "Soon",
                                       "Unknown", "Not due", "Tracking only"};
  return kNames[s];
}

namespace {

const char* due_text(const DueInfo& d, const Settings& s, bool brief, char* out, size_t size) {
  const Unit unit = static_cast<Unit>(s.unit);
  char span[32], days[32];
  span[0] = days[0] = 0;
  if (d.status == kTrackOnly) {
    snprintf(out, size, "No interval set");
    return out;
  }
  if (d.status == kUnknown && d.unsure) {
    snprintf(out, size, "Last job not certain");
    return out;
  }
  if (d.has_distance) fmt_span(d.left, unit, span, sizeof(span));
  if (d.has_days) fmt_days(d.days_left, days, sizeof(days));
  const bool over_distance = d.has_distance && d.left < 0,
             over_days = d.has_days && d.days_left < 0;
  if (over_distance && over_days && !brief)
    snprintf(out, size, "Overdue by %s, %s", span, days);
  else if (over_distance || over_days)
    snprintf(out, size, "Overdue by %s", over_distance ? span : days);
  else if (d.has_distance && !d.left)
    snprintf(out, size, "Due now");
  else if (d.has_days && !d.days_left)
    snprintf(out, size, "Due today");
  else if (span[0] && days[0])
    snprintf(out, size, "%s or %s%s", span, days, brief ? "" : " left");
  else if (span[0] || days[0])
    snprintf(out, size, "%s%s", span[0] ? span : days,
             !d.partial ? " left"
             : brief    ? " or sooner"
                        : " left, or sooner");
  else if (!d.last)
    snprintf(out, size, "No job recorded");
  else if (!d.base)
    snprintf(out, size, "No job that restarts it");
  else if (d.uncompared)
    snprintf(out, size, "Mileage not compared");
  else if (d.replaced)
    snprintf(out, size, "Odometer was replaced");
  else
    snprintf(out, size, "Cannot be worked out");
  return out;
}

}  // namespace

const char* fmt_due(const DueInfo& d, const Settings& s, char* out, size_t size) {
  return due_text(d, s, false, out, size);
}
const char* fmt_due_brief(const DueInfo& d, const Settings& s, char* out, size_t size) {
  return due_text(d, s, true, out, size);
}

const char* fmt_state(const DueInfo& d, const Settings& s, char* out, size_t size) {
  char left[64];
  fmt_due(d, s, left, sizeof(left));
  if (d.status <= kDueNow)
    snprintf(out, size, "%s", left);
  else
    snprintf(out, size, "%s: %s", status_name(d.status), left);
  return out;
}

const char* fmt_threshold(const DueInfo& d, const Settings& s, char* out, size_t size) {
  char at[32], day[24];
  if (d.has_due_at) fmt_reading(Reading::at(d.due_at), static_cast<Unit>(s.unit), at, sizeof(at));
  if (d.has_due_day) fmt_date(Date::at(d.due_day), s.date_format, day, sizeof(day));
  if (d.has_due_at && d.has_due_day)
    snprintf(out, size, "Due at %s or %s", at, day);
  else if (d.has_due_at)
    snprintf(out, size, "Due at %s", at);
  else if (d.has_due_day)
    snprintf(out, size, "Due on %s", day);
  else
    out[0] = 0;
  return out;
}

const char* fmt_part(const Part& p, char* out, size_t size) {
  const PartPreset* preset = part_preset_find(p.preset);
  snprintf(out, size, "%s%s", preset ? preset->name : "Part",
           p.position == kFront  ? ", front"
           : p.position == kRear ? ", rear"
                                 : "");
  return out;
}

const char* fit_name(const Usage& u) {
  return u.fitted ? "Fitted" : u.ever ? "Removed" : "Not fitted";
}

bool has_usage(const Usage& u, Unit unit) {
  return u.any_distance && (u.complete || u.distance >= mm_per(unit));
}

const char* fmt_usage(const Usage& u, Unit unit, char* out, size_t size) {
  char span[32];
  if (!has_usage(u, unit))
    snprintf(out, size, "Unknown");
  else
    snprintf(out, size, "%s%s", u.complete ? "" : "At least ",
             fmt_span(u.distance, unit, span, sizeof(span)));
  return out;
}

const char* fmt_usage_brief(const Usage& u, Unit unit, char* out, size_t size) {
  char n[16];
  if (u.complete || !has_usage(u, unit)) return fmt_usage(u, unit, out, size);
  snprintf(out, size, "%s+ %s", fmt_number(to_units_down(u.distance, unit), n, sizeof(n)),
           unit_name(unit));
  return out;
}

}  // namespace garage
