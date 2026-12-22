// SPDX-License-Identifier: MPL-2.0
#include "app/phone.hpp"

#include <algorithm>
#include <stdio.h>
#include <string.h>

#include "ui/format.hpp"

namespace garage {
namespace {

const char* const kNames[] = {"Home", "Schedule", "Parts", "History", "Status"};
const char* const kFilters[] = {"All", "Due and soon", "Favorites", "Unknown"};
const unsigned kRows = 12;  // of a list at a time: well inside the page's 4 KiB

const char* name_of(uint32_t item) {
  if (!item) return "Odometer";
  const CatalogEntry* c = catalog_find(static_cast<uint16_t>(item));
  return c ? c->name : "Item";
}

/* The window of a list that is written, filled row by row. */
struct Window {
  char keys[kRows][16], texts[kRows][121];
  nbt::app::Companion::Row rows[kRows];
  unsigned first, total, count;
  explicit Window(unsigned from) : first(from), total(0), count(0) {}
  bool reached() const { return count || !total; }
  /* The next row's text, or NULL when it is outside the window. */
  char* next(uint32_t key) {
    const unsigned at = total++;
    if (at < first || count == kRows) return NULL;
    snprintf(keys[count], sizeof(keys[count]), "%u", static_cast<unsigned>(key));
    rows[count].key = keys[count];
    rows[count].text = texts[count];
    return texts[count++];
  }
};

}  // namespace

Phone::Phone()
    : view_(0),
      filter_(0),
      first_(0),
      changed_(true),
      written_(false),
      failed_(0),
      minute_(-1),
      car_(0),
      revision_(0),
      motion_(kMotionUnknown),
      at_(0) {}

bool Phone::update(Notebook& book, uint64_t now, int32_t clock_minute) {
  if (!page_.available()) return true;
  for (nbt::app::Companion::Event e; page_.next(&e);) {
    unsigned first;
    if (!strcmp(e.id, "view")) {
      for (unsigned i = 0; i < kViews; ++i)
        if (!strcmp(e.value, kNames[i]) && view_ != i) view_ = i, first_ = 0, changed_ = true;
    } else if (!strcmp(e.id, "filter")) {
      for (unsigned i = 0; i < 4; ++i)
        if (!strcmp(e.value, kFilters[i]) && filter_ != i) filter_ = i, first_ = 0, changed_ = true;
    } else if (!strcmp(e.id, "rows") && nbt::app::Companion::window(e, &first)) {
      first_ = first;
      changed_ = true;
    }
  }
  if (book.book().config.active != car_) {  // another car's lists
    car_ = book.book().config.active;
    first_ = 0;
    changed_ = true;
  }
  if (clock_minute != minute_ || book.data_revision() != revision_ ||
      (view_ == kStatus && book.motion() != motion_))
    changed_ = true;
  // After refusals in a row less often: every 1, 2, 4... up to 32 seconds.
  if (!changed_ || (written_ && now - at_ < (uint64_t(1000) << std::min(failed_, 5u)))) return true;
  written_ = true;
  minute_ = clock_minute;
  at_ = now;
  revision_ = book.data_revision();
  motion_ = book.motion();
  if (!build(book)) {  // the list got shorter: from its start again
    first_ = 0;
    build(book);
  }
  /* A write that failed may have reached the phone all the same. If the page is
   * by now what was last written with success, the SDK would not write it again:
   * this line makes it another one. */
  if (failed_) page_.text("Sent again: an update was not written.");
  changed_ = !page_.publish();
  failed_ = changed_ ? failed_ + 1 : 0;
  return !changed_;
}

bool Phone::build(Notebook& book) {
  page_.begin();
  page_.title("GarageBook");
  if (!book.usable()) {
    page_.text("The book needs attention: open GarageBook in the car.");
    return true;
  }
  as_of(book);
  page_.choice("view", "Show", kNames[view_], kNames, kViews);
  switch (view_) {
    case kSchedule:
      return schedule(book);
    case kParts:
      return parts(book);
    case kHistory:
      return history(book.book());
    case kStatus:
      status(book);
      break;
    default:
      home(book);
      break;
  }
  return true;
}

/* On every page: whose book this is, and of when. The phone keeps the last page
 * when GarageBook stands behind iDrive or has ended. */
void Phone::as_of(const Notebook& n) {
  const Config& c = n.book().config;
  char text[121], day[24], at[40];
  at[0] = 0;
  if (n.today().known && minute_ >= 0) {
    const int hour = minute_ / 60, minute = minute_ % 60;
    fmt_date(n.today(), c.settings.date_format, day, sizeof(day));
    if (c.settings.date_format == kMonthFirst)
      snprintf(at, sizeof(at), ", as of %s %d:%02d %s", day, (hour + 11) % 12 + 1, minute,
               hour < 12 ? "AM" : "PM");
    else
      snprintf(at, sizeof(at), ", as of %s %02d:%02d", day, hour, minute);
  }
  snprintf(text, sizeof(text), "Car %u%s", c.active + 1u,
           at[0] ? at : ", as of the last time GarageBook was open");
  page_.text(text);
  if (n.loaded() == kUsePrevious)
    page_.text(
        "The book is damaged. This is the copy from before the last save: repair it in the car.");
}

/* What every distance on the page is worked out from. */
void Phone::mileage(const Notebook& n) {
  const Config& c = n.book().config;
  const Profile& car = c.profiles[c.active];
  char text[121], of[80], odo[32];
  if (!car.odo.known)
    snprintf(text, sizeof(text), "Mileage %s",
             n.unchecked() ? "not checked with the cluster yet" : "not known");
  else if (n.live())
    snprintf(text, sizeof(text), "%s, read from the car at that time",
             fmt_reading(car.odo, static_cast<Unit>(c.settings.unit), odo, sizeof(odo)));
  else
    snprintf(text, sizeof(text), "%s%s%s",
             n.unchecked() ? "" : "Last known: ", n.mileage_of(of, sizeof(of)),
             n.unchecked() ? ". The car says something else: check it" : "");
  page_.text(text);
}

void Phone::home(Notebook& n) {
  const Book& b = n.book();
  const Settings& set = b.config.settings;
  char text[121], left[64];
  mileage(n);
  unsigned counts[3] = {0, 0, 0}, partly = 0, shown = 0;
  for (size_t i = 0; i < n.due_count(); ++i) {
    const DueRow& r = n.due_at(i);
    const Status s = r.due.status;
    if (s <= kDueNow)
      ++counts[0];
    else if (s == kSoon)
      ++counts[1], partly += r.due.partial;
    else if (s == kUnknown)
      ++counts[2];
    if (shown >= 5 || (s > kSoon && s != kNotDue)) continue;
    ++shown;
    snprintf(text, sizeof(text), "%s: %s", name_of(r.schedule->item),
             fmt_state(r.due, set, left, sizeof(left)));
    page_.text(text);
  }
  if (!shown)
    page_.text(n.due_count() ? "No service can be worked out yet." : "Nothing is tracked yet.");
  snprintf(text, sizeof(text), "%u due or overdue, %u due soon, %u not known", counts[0], counts[1],
           counts[2]);
  if (partly) {
    const size_t at = strlen(text);
    snprintf(text + at, sizeof(text) - at, ". %u of those soon may be due already", partly);
  }
  page_.text(text);
}

bool Phone::schedule(Notebook& n) {
  const Settings& set = n.book().config.settings;
  mileage(n);
  page_.choice("filter", "Which", kFilters[filter_], kFilters, 4);
  Window w(first_);
  for (size_t i = 0; i < n.due_count(); ++i) {
    const DueRow& r = n.due_at(i);
    const Status s = r.due.status;
    if ((filter_ == 1 && s > kSoon) || (filter_ == 2 && !r.schedule->favorite) ||
        (filter_ == 3 && s != kUnknown))
      continue;
    char* text = w.next(r.schedule->item);
    if (!text) continue;
    char left[64];
    snprintf(text, sizeof(w.texts[0]), "%s: %s", name_of(r.schedule->item),
             fmt_state(r.due, set, left, sizeof(left)));
  }
  if (!w.total)
    page_.text(n.due_count() ? "Nothing here." : "Nothing is tracked yet.");
  else
    page_.list("rows", "Schedule", w.total, w.first, w.rows, w.count);
  return w.reached();
}

bool Phone::parts(Notebook& n) {
  const Book& b = n.book();
  mileage(n);
  const Unit unit = static_cast<Unit>(b.config.settings.unit);
  Window w(first_);
  for (uint32_t i = b.config.part_count; i-- > 0;) {
    const Part& p = b.config.parts[i];
    if (p.profile != b.config.active) continue;
    char* text = w.next(p.id);
    if (!text) continue;
    const Usage u = b.usage(p);
    char name[64], use[48], day[24];
    if (!u.ever) {  // its fitting was voided
      snprintf(text, sizeof(w.texts[0]), "%s: %s", fmt_part(p, name, sizeof(name)), fit_name(u));
      continue;
    }
    snprintf(text, sizeof(w.texts[0]), "%s: %s, installed %s, use %s",
             fmt_part(p, name, sizeof(name)), fit_name(u),
             fmt_date(u.since, b.config.settings.date_format, day, sizeof(day)),
             fmt_usage(u, unit, use, sizeof(use)));
  }
  if (!w.total)
    page_.text("No parts yet.");
  else
    page_.list("rows", "Parts, newest first", w.total, w.first, w.rows, w.count);
  return w.reached();
}

bool Phone::history(const Book& b) {
  const Unit unit = static_cast<Unit>(b.config.settings.unit);
  Window w(first_);
  for (uint32_t i = b.event_count(); i-- > 0;) {
    const Event& e = b.event(i);
    if (e.profile != b.config.active || e.link_kind == kVoids) continue;
    char* text = w.next(e.id);
    if (!text) continue;
    const Part* p = e.kind == kPartEvent ? b.part(e.item) : NULL;
    char name[64], day[24], odo[32];
    uint8_t how = 0;
    const bool replaced = b.replaced(i, &how);
    snprintf(text, sizeof(w.texts[0]), "%s: %s, %s, %s%s",
             p ? fmt_part(*p, name, sizeof(name)) : name_of(e.item), action_name(e.action),
             fmt_date(e.date, b.config.settings.date_format, day, sizeof(day)),
             fmt_reading(e.odo, unit, odo, sizeof(odo)),
             replaced                   ? (how == kVoids ? " (voided)" : " (corrected later)")
             : e.link_kind == kCorrects ? " (correction)"
                                        : "");
  }
  if (!w.total)
    page_.text("No records yet.");
  else
    page_.list("rows", "Records, last saved first", w.total, w.first, w.rows, w.count);
  return w.reached();
}

void Phone::status(Notebook& n) {
  char text[121];
  snprintf(text, sizeof(text), "%u of %u records", static_cast<unsigned>(n.book().event_count()),
           static_cast<unsigned>(kMaxEvents));
  page_.text(text);
  page_.text(n.motion() == kMoving          ? "The car is moving: the car shows the summary only."
             : n.motion() == kStandingStill ? "The car is standing still."
                                            : "No speed from the car.");
  const Settings& set = n.book().config.settings;
  char lead[32];
  if (set.reminders)
    snprintf(text, sizeof(text), "Shown as Soon from %s or %u days before.",
             fmt_reading(Reading::at(set.lead), static_cast<Unit>(set.unit), lead, sizeof(lead)),
             set.lead_days);
  else
    snprintf(text, sizeof(text), "Soon before due is off.");
  page_.text(text);
  page_.text("This page only shows the book. Changes are made in the parked car.");
  page_.text("It is kept up to date while GarageBook is open in the car.");
}

}  // namespace garage
