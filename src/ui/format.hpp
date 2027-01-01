// SPDX-License-Identifier: MPL-2.0
#ifndef GARAGE_UI_FORMAT_HPP
#define GARAGE_UI_FORMAT_HPP

#include <stddef.h>

#include "core/book.hpp"

namespace garage {

/* Each returns `out`, always ended. */
const char* fmt_number(int32_t n, char* out, size_t size);  // 86,420
const char* fmt_reading(const Reading& r, Unit unit, char* out,
                        size_t size);  // "86,420 mi", "Unknown mileage"
/* A distance left or run: "1,080 mi", "under 1 mi". */
const char* fmt_span(Mm mm, Unit unit, char* out, size_t size);
const char* fmt_date(const Date& d, uint8_t format, char* out,
                     size_t size);                            // "12/22/2026", "Unknown date"
const char* fmt_days(int32_t days, char* out, size_t size);   // "1 day", "45 days", "14 months"
const char* fmt_records(uint32_t n, char* out, size_t size);  // "1 record", "12 records"
const char* month_short(int month);

const char* status_name(Status s);
/* Says by itself when it is due or over: "1,080 mi left", "Overdue by 12 days", "No interval
 * set"... */
const char* fmt_due(const DueInfo& d, const Settings& s, char* out, size_t size);
/* The same in fewer words, for beside a long name: one limit for "Overdue by 900 mi, 12 days",
 * "900 mi or 2 months" for what is left. */
const char* fmt_due_brief(const DueInfo& d, const Settings& s, char* out, size_t size);
/* The same with the status in front where that does not say it: "Soon: 80 mi left". */
const char* fmt_state(const DueInfo& d, const Settings& s, char* out, size_t size);
/* "Due at 87,500 mi or 06/30/2027"; empty when no threshold is known. */
const char* fmt_threshold(const DueInfo& d, const Settings& s, char* out, size_t size);
const char* fmt_part(const Part& p, char* out, size_t size);  // "Brake pad set, front"
/* "Fitted", "Removed", or "Not fitted" when no fitting counts any more. */
const char* fit_name(const Usage& u);
/* Whether there is a distance to tell: "at least 0 mi" says nothing. */
bool has_usage(const Usage& u, Unit unit);
/* "12,300 mi", "At least 4,000 mi", "Unknown" */
const char* fmt_usage(const Usage& u, Unit unit, char* out, size_t size);
/* "12,300 mi", "4,000+ mi", "Unknown" */
const char* fmt_usage_brief(const Usage& u, Unit unit, char* out, size_t size);

}  // namespace garage

#endif
